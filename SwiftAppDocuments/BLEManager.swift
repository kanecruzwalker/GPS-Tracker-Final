//
//  BLEManager.swift
//  GPSTrackerApp
//
//  Manages Bluetooth Low Energy scanning for proximity finding
//  With haptic feedback for proximity indication
//

import Foundation
import CoreBluetooth
import SwiftUI
import UIKit

// MARK: - Haptic Manager

class HapticManager {
    static let shared = HapticManager()
    
    private var feedbackGenerator: UIImpactFeedbackGenerator?
    private var hapticTimer: Timer?
    private var isRunning = false
    
    private init() {}
    
    /// Start haptic feedback pattern based on proximity level
    func startHaptics(for proximity: ProximityLevel) {
        stopHaptics()
        
        guard proximity != .unknown else { return }
        
        isRunning = true
        
        // Configure feedback intensity and interval based on proximity
        let (style, interval): (UIImpactFeedbackGenerator.FeedbackStyle, TimeInterval) = {
            switch proximity {
            case .immediate:
                return (.heavy, 0.15)    // Strong, very fast
            case .near:
                return (.medium, 0.3)    // Medium, fast
            case .medium:
                return (.light, 0.5)     // Light, moderate
            case .far:
                return (.soft, 1.0)      // Soft, slow
            case .unknown:
                return (.soft, 2.0)      // Won't reach here
            }
        }()
        
        feedbackGenerator = UIImpactFeedbackGenerator(style: style)
        feedbackGenerator?.prepare()
        
        // Fire immediately
        feedbackGenerator?.impactOccurred()
        
        // Then repeat at interval
        hapticTimer = Timer.scheduledTimer(withTimeInterval: interval, repeats: true) { [weak self] _ in
            guard self?.isRunning == true else { return }
            self?.feedbackGenerator?.impactOccurred()
        }
    }
    
    /// Stop all haptic feedback
    func stopHaptics() {
        isRunning = false
        hapticTimer?.invalidate()
        hapticTimer = nil
        feedbackGenerator = nil
    }
    
    /// Single haptic tap (for events like device found)
    func tap(_ style: UIImpactFeedbackGenerator.FeedbackStyle = .medium) {
        let generator = UIImpactFeedbackGenerator(style: style)
        generator.impactOccurred()
    }
    
    /// Success notification (device found!)
    func success() {
        let generator = UINotificationFeedbackGenerator()
        generator.notificationOccurred(.success)
    }
    
    /// Warning notification
    func warning() {
        let generator = UINotificationFeedbackGenerator()
        generator.notificationOccurred(.warning)
    }
}

// MARK: - BLE Configuration

struct BLEConfig {
    // Must match the ESP32 beacon UUIDs in ble_beacon.h
    static let proximityServiceUUID = CBUUID(string: "12345678-1234-5678-1234-56789abcdef0")
    static let rssiCharacteristicUUID = CBUUID(string: "12345678-1234-5678-1234-56789abcdef1")
    static let deviceName = "GPS-Tracker"
}

// MARK: - Proximity Level

enum ProximityLevel: String {
    case unknown = "Unknown"
    case far = "Far"
    case medium = "Getting Closer"
    case near = "Near"
    case immediate = "Very Close!"
    
    var color: Color {
        switch self {
        case .unknown: return .gray
        case .far: return .blue
        case .medium: return .yellow
        case .near: return .orange
        case .immediate: return .green
        }
    }
    
    var icon: String {
        switch self {
        case .unknown: return "questionmark.circle"
        case .far: return "circle.dotted"
        case .medium: return "circle.bottomhalf.filled"
        case .near: return "circle.fill"
        case .immediate: return "checkmark.circle.fill"
        }
    }
    
    static func from(rssi: Int) -> ProximityLevel {
        // RSSI ranges - adjusted for real-world use:
        // -30 to -55: Very close (immediate) - within ~1-2m
        // -55 to -70: Near - within ~2-5m
        // -70 to -85: Medium - within ~5-10m
        // -85 to -95: Far - beyond 10m
        // Below -95: Unknown/too weak
        
        if rssi >= -55 { return .immediate }
        if rssi >= -70 { return .near }
        if rssi >= -85 { return .medium }
        if rssi >= -95 { return .far }
        return .unknown
    }
}

// MARK: - Kalman Filter for RSSI Smoothing

class KalmanFilter {
    private var estimate: Double = -70  // Initial estimate
    private var errorEstimate: Double = 10  // Initial uncertainty
    private let errorMeasurement: Double = 5  // Measurement noise (tunable)
    private let processNoise: Double = 1  // Process noise (tunable)
    
    func update(_ measurement: Double) -> Double {
        // Prediction step
        errorEstimate += processNoise
        
        // Update step
        let kalmanGain = errorEstimate / (errorEstimate + errorMeasurement)
        estimate = estimate + kalmanGain * (measurement - estimate)
        errorEstimate = (1 - kalmanGain) * errorEstimate
        
        return estimate
    }
    
    func reset() {
        estimate = -70
        errorEstimate = 10
    }
}

// MARK: - Discovered Device

struct DiscoveredTracker: Identifiable {
    let id: UUID
    let name: String
    let rssi: Int
    let peripheral: CBPeripheral
    var lastSeen: Date
    
    var proximity: ProximityLevel {
        ProximityLevel.from(rssi: rssi)
    }
    
    var signalPercentage: Double {
        // Convert RSSI (-100 to -30) to percentage (0 to 100)
        let minRSSI = -100.0
        let maxRSSI = -30.0
        let clamped = min(max(Double(rssi), minRSSI), maxRSSI)
        return (clamped - minRSSI) / (maxRSSI - minRSSI) * 100
    }
}

// MARK: - BLE Manager

@MainActor
class BLEManager: NSObject, ObservableObject {
    // MARK: - Published State
    
    @Published var isScanning = false
    @Published var isBluetoothOn = false
    @Published var discoveredTracker: DiscoveredTracker?
    @Published var rssiHistory: [Int] = []
    @Published var errorMessage: String?
    @Published var isConnected = false
    @Published var hapticsEnabled = true  // User can toggle this
    
    // MARK: - Private Properties
    
    private var centralManager: CBCentralManager!
    private var connectedPeripheral: CBPeripheral?
    private var rssiCharacteristic: CBCharacteristic?
    private var rssiTimer: Timer?
    private var lastProximityLevel: ProximityLevel = .unknown  // Track for haptic changes
    private var hasFoundTracker = false  // Track if we've ever found the tracker
    
    // Kalman filter for smooth RSSI
    private var kalmanFilter = KalmanFilter()
    private var kalmanRSSI: Double = -100
    
    // Hysteresis: require signal to change by this much to switch levels
    private let hysteresisThreshold: Double = 4.0
    private var stableProximity: ProximityLevel = .unknown
    
    // Keep last 10 RSSI readings for backup averaging
    private let maxRssiHistory = 10
    
    // MARK: - Computed Properties
    
    var smoothedRSSI: Int {
        // Use Kalman-filtered value
        return Int(kalmanRSSI)
    }
    
    var currentProximity: ProximityLevel {
        guard discoveredTracker != nil else { return .unknown }
        
        // Get raw proximity from Kalman-filtered RSSI
        let rawProximity = ProximityLevel.from(rssi: smoothedRSSI)
        
        // Apply hysteresis - only change if significantly different
        // This prevents jumping between states
        if shouldChangeProximity(from: stableProximity, to: rawProximity) {
            stableProximity = rawProximity
        }
        
        return stableProximity
    }
    
    // MARK: - Hysteresis Logic
    
    private func shouldChangeProximity(from current: ProximityLevel, to new: ProximityLevel) -> Bool {
        // Always allow change if current is unknown
        if current == .unknown { return true }
        
        // Get threshold values for each level
        let currentThreshold = thresholdForLevel(current)
        let newThreshold = thresholdForLevel(new)
        
        // Only change if RSSI has moved significantly past the boundary
        let rssi = kalmanRSSI
        
        // Moving to a closer state (stronger signal)
        if newThreshold > currentThreshold {
            return rssi >= (newThreshold + hysteresisThreshold)
        }
        
        // Moving to a farther state (weaker signal)
        if newThreshold < currentThreshold {
            return rssi <= (currentThreshold - hysteresisThreshold)
        }
        
        return false
    }
    
    private func thresholdForLevel(_ level: ProximityLevel) -> Double {
        switch level {
        case .immediate: return -55
        case .near: return -70
        case .medium: return -85
        case .far: return -95
        case .unknown: return -100
        }
    }
    
    // MARK: - Initialization
    
    override init() {
        super.init()
        centralManager = CBCentralManager(delegate: nil, queue: nil)
        centralManager.delegate = self
    }
    
    // MARK: - Public Methods
    
    func startScanning() {
        guard centralManager.state == .poweredOn else {
            errorMessage = "Bluetooth is not available"
            return
        }
        
        print("🔵 [BLE] Starting scan for GPS-Tracker...")
        errorMessage = nil
        isScanning = true
        rssiHistory.removeAll()
        
        // Scan for ALL devices and filter by name
        // This is more reliable than filtering by service UUID during scan
        centralManager.scanForPeripherals(
            withServices: nil,
            options: [CBCentralManagerScanOptionAllowDuplicatesKey: true]
        )
    }
    
    func stopScanning() {
        print("🔵 [BLE] Stopping scan")
        centralManager.stopScan()
        isScanning = false
        rssiTimer?.invalidate()
        rssiTimer = nil
        
        // Stop haptic feedback
        HapticManager.shared.stopHaptics()
        lastProximityLevel = .unknown
        hasFoundTracker = false
        
        // Reset filters
        kalmanFilter.reset()
        kalmanRSSI = -100
        stableProximity = .unknown
        
        // Disconnect if connected
        if let peripheral = connectedPeripheral {
            centralManager.cancelPeripheralConnection(peripheral)
        }
        
        // Clear all stale data
        discoveredTracker = nil
        rssiHistory.removeAll()
        isConnected = false
    }
    
    func connectToTracker() {
        guard let tracker = discoveredTracker else {
            errorMessage = "No tracker found"
            return
        }
        
        print("🔵 [BLE] Connecting to tracker...")
        centralManager.connect(tracker.peripheral, options: nil)
    }
    
    // MARK: - Private Methods
    
    private func addRSSI(_ rssi: Int) {
        // Keep raw history for backup
        rssiHistory.append(rssi)
        if rssiHistory.count > maxRssiHistory {
            rssiHistory.removeFirst()
        }
        
        // Update Kalman filter
        kalmanRSSI = kalmanFilter.update(Double(rssi))
    }
    
    private func updateHapticsForProximity() {
        guard hapticsEnabled else { return }
        
        let newProximity = currentProximity
        
        // Only update haptics if proximity level changed
        if newProximity != lastProximityLevel {
            print("🔵 [BLE] Proximity changed: \(lastProximityLevel.rawValue) → \(newProximity.rawValue)")
            lastProximityLevel = newProximity
            
            if newProximity == .unknown {
                HapticManager.shared.stopHaptics()
            } else {
                HapticManager.shared.startHaptics(for: newProximity)
            }
        }
    }
    
    private func startRSSIPolling() {
        rssiTimer?.invalidate()
        rssiTimer = Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in
            Task { @MainActor in
                self?.connectedPeripheral?.readRSSI()
            }
        }
    }
}

// MARK: - CBCentralManagerDelegate

extension BLEManager: CBCentralManagerDelegate {
    nonisolated func centralManagerDidUpdateState(_ central: CBCentralManager) {
        Task { @MainActor in
            switch central.state {
            case .poweredOn:
                print("🔵 [BLE] Bluetooth is ON")
                isBluetoothOn = true
                errorMessage = nil
            case .poweredOff:
                print("🔵 [BLE] Bluetooth is OFF")
                isBluetoothOn = false
                errorMessage = "Please turn on Bluetooth"
                isScanning = false
            case .unauthorized:
                print("🔵 [BLE] Bluetooth unauthorized")
                isBluetoothOn = false
                errorMessage = "Bluetooth permission denied"
            case .unsupported:
                print("🔵 [BLE] Bluetooth unsupported")
                isBluetoothOn = false
                errorMessage = "Bluetooth not supported"
            default:
                print("🔵 [BLE] Bluetooth state: \(central.state.rawValue)")
                isBluetoothOn = false
            }
        }
    }
    
    nonisolated func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral, advertisementData: [String: Any], rssi RSSI: NSNumber) {
        let rssiValue = RSSI.intValue
        
        // Get device name from peripheral or advertisement data
        let name = peripheral.name ?? advertisementData[CBAdvertisementDataLocalNameKey] as? String ?? ""
        
        // Check if this is our tracker by name
        guard name.contains("GPS-Tracker") || name.contains("GPS Tracker") else {
            return
        }
        
        Task { @MainActor in
            // print("🔵 [BLE] Found tracker: \(name), RSSI: \(rssiValue)")
            
            // First time finding tracker - success haptic!
            if !self.hasFoundTracker {
                self.hasFoundTracker = true
                if self.hapticsEnabled {
                    HapticManager.shared.success()
                }
                print("🔵 [BLE] 🎉 Tracker found! Starting haptic feedback")
            }
            
            self.addRSSI(rssiValue)
            
            self.discoveredTracker = DiscoveredTracker(
                id: peripheral.identifier,
                name: name,
                rssi: rssiValue,
                peripheral: peripheral,
                lastSeen: Date()
            )
            
            // Update haptics based on current proximity
            self.updateHapticsForProximity()
        }
    }
    
    nonisolated func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        Task { @MainActor in
            print("🔵 [BLE] Connected to tracker!")
            isConnected = true
            connectedPeripheral = peripheral
            peripheral.delegate = self
            
            // Discover services
            peripheral.discoverServices([BLEConfig.proximityServiceUUID])
            
            // Start RSSI polling
            startRSSIPolling()
        }
    }
    
    nonisolated func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        Task { @MainActor in
            print("🔵 [BLE] Disconnected from tracker")
            isConnected = false
            connectedPeripheral = nil
            rssiCharacteristic = nil
            rssiTimer?.invalidate()
            
            // Restart scanning if we were scanning
            if isScanning {
                startScanning()
            }
        }
    }
    
    nonisolated func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        Task { @MainActor in
            print("🔵 [BLE] Failed to connect: \(error?.localizedDescription ?? "unknown")")
            errorMessage = "Failed to connect to tracker"
            isConnected = false
        }
    }
}

// MARK: - CBPeripheralDelegate

extension BLEManager: CBPeripheralDelegate {
    nonisolated func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard error == nil else {
            Task { @MainActor in
                print("🔵 [BLE] Service discovery error: \(error!.localizedDescription)")
            }
            return
        }
        
        guard let services = peripheral.services else { return }
        
        for service in services {
            Task { @MainActor in
                print("🔵 [BLE] Found service: \(service.uuid)")
            }
            
            if service.uuid == BLEConfig.proximityServiceUUID {
                peripheral.discoverCharacteristics([BLEConfig.rssiCharacteristicUUID], for: service)
            }
        }
    }
    
    nonisolated func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard error == nil else {
            Task { @MainActor in
                print("🔵 [BLE] Characteristic discovery error: \(error!.localizedDescription)")
            }
            return
        }
        
        guard let characteristics = service.characteristics else { return }
        
        for characteristic in characteristics {
            Task { @MainActor in
                print("🔵 [BLE] Found characteristic: \(characteristic.uuid)")
            }
            
            if characteristic.uuid == BLEConfig.rssiCharacteristicUUID {
                Task { @MainActor in
                    rssiCharacteristic = characteristic
                }
                
                // Subscribe to notifications
                peripheral.setNotifyValue(true, for: characteristic)
                
                // Read initial value
                peripheral.readValue(for: characteristic)
            }
        }
    }
    
    nonisolated func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, let data = characteristic.value, !data.isEmpty else { return }
        
        // RSSI value is sent as a single signed byte
        let rssi = Int(Int8(bitPattern: data[0]))
        
        Task { @MainActor in
            print("🔵 [BLE] RSSI from characteristic: \(rssi)")
            addRSSI(rssi)
        }
    }
    
    nonisolated func peripheral(_ peripheral: CBPeripheral, didReadRSSI RSSI: NSNumber, error: Error?) {
        guard error == nil else { return }
        
        Task { @MainActor in
            let rssi = RSSI.intValue
            addRSSI(rssi)
            
            // Update discovered tracker with new RSSI
            if var tracker = discoveredTracker {
                discoveredTracker = DiscoveredTracker(
                    id: tracker.id,
                    name: tracker.name,
                    rssi: rssi,
                    peripheral: tracker.peripheral,
                    lastSeen: Date()
                )
            }
            
            // Update haptics based on new proximity
            updateHapticsForProximity()
        }
    }
}
