//
//  TrackerViewModel.swift
//  GPSTrackerApp
//
//  Manages tracker state and coordinates API calls
//  v2: Improved polling - waits for fresh location after commands
//

import Foundation
import SwiftUI

@MainActor
class TrackerViewModel: ObservableObject {
    // MARK: - Published State
    
    @Published var location: TrackerLocation?
    @Published var status: TrackerStatus?
    @Published var isLoading = false
    @Published var isConnected = false
    @Published var errorMessage: String?
    @Published var lastCommand: String?
    @Published var lastUpdateTime: String?
    @Published var statusMessage: String?
    
    // MARK: - Private
    
    private let api = TrackerAPI.shared
    private var refreshTimer: Timer?
    private let dateFormatter: DateFormatter = {
        let df = DateFormatter()
        df.dateFormat = "h:mm:ss a"
        return df
    }()
    
    // MARK: - Initialization
    
    init() {
        // Optional: Start auto-refresh timer
        // startAutoRefresh(interval: 30)
    }
    
    deinit {
        refreshTimer?.invalidate()
    }
    
    // MARK: - Public Methods
    
    /// Check if the cloud backend is reachable
    func checkConnection() async {
        do {
            isConnected = try await api.checkHealth()
            errorMessage = nil
        } catch {
            isConnected = false
            errorMessage = "Cannot connect to cloud"
        }
    }
    
    /// Send a BLE command without waiting for confirmation (fire-and-forget)
    /// Used by Find Nearby to avoid status refresh overwriting optimistic update
    func sendBLECommandQuick(_ command: String) async {
        do {
            _ = try await api.sendCommand(command)
            // Don't wait, don't refresh - just fire and forget
        } catch {
            print("BLE quick command failed: \(error)")
        }
    }
    
    /// Send a command to the tracker
    func sendCommand(_ command: String) async {
        isLoading = true
        lastCommand = command
        errorMessage = nil
        statusMessage = "Sending \(command) command..."
        
        do {
            let response = try await api.sendCommand(command)
            
            if response.success {
                statusMessage = "Command sent! Waiting for tracker..."
                
                if command == "WIFI" || command == "CELL" {
                    // Poll for new location (tracker polls every 30s, processing takes ~20s)
                    await pollForNewLocation(maxAttempts: 4, delaySeconds: 15)
                } else if command == "STATUS" {
                    // Wait for status update
                    await pollForNewStatus(maxAttempts: 3, delaySeconds: 15)
                } else if command == "BLE_START" || command == "BLE_STOP" {
                    // BLE commands are fast - optimistically update UI immediately
                    let newBleState = (command == "BLE_START")
                    
                    // Update status optimistically (instant feedback)
                    if let currentStatus = status {
                        status = TrackerStatus(
                            battery: currentStatus.battery,
                            signal: currentStatus.signal,
                            bleActive: newBleState,
                            updatedAt: currentStatus.updatedAt,
                            timestamp: currentStatus.timestamp
                        )
                    }
                    
                    statusMessage = newBleState ? "BLE activated!" : "BLE deactivated!"
                    
                    // Wait for tracker to process, then confirm with actual status
                    try? await Task.sleep(nanoseconds: 40_000_000_000) // 40 seconds for tracker poll cycle
                    await refreshStatus()
                }
            } else {
                errorMessage = response.message ?? "Command failed"
                statusMessage = nil
            }
        } catch {
            errorMessage = error.localizedDescription
            statusMessage = nil
        }
        
        isLoading = false
        lastCommand = nil
        
        // Clear status message after a delay
        Task {
            try? await Task.sleep(nanoseconds: 3_000_000_000)
            await MainActor.run {
                self.statusMessage = nil
            }
        }
    }
    
    /// Poll for new location until we get one newer than current
    private func pollForNewLocation(maxAttempts: Int, delaySeconds: Int) async {
        let originalTimestamp = location?.receivedAt
        
        for attempt in 1...maxAttempts {
            statusMessage = "Waiting for location... (\(attempt)/\(maxAttempts))"
            
            // Wait before checking
            try? await Task.sleep(nanoseconds: UInt64(delaySeconds) * 1_000_000_000)
            
            // Fetch latest location
            do {
                let newLocation = try await api.getLocation()
                
                // Check if this is newer than what we had
                if newLocation.receivedAt != originalTimestamp {
                    // Got a new location!
                    location = newLocation
                    lastUpdateTime = dateFormatter.string(from: Date())
                    errorMessage = nil
                    statusMessage = "Location updated!"
                    return
                }
            } catch {
                // Continue polling even if one fetch fails
                print("Poll attempt \(attempt) failed: \(error)")
            }
        }
        
        // If we get here, we didn't get a new location
        statusMessage = "Timeout - tap refresh to check again"
        
        // Still refresh to show latest data
        await refreshLocation()
    }
    
    /// Poll for new status
    private func pollForNewStatus(maxAttempts: Int, delaySeconds: Int) async {
        for attempt in 1...maxAttempts {
            statusMessage = "Waiting for status... (\(attempt)/\(maxAttempts))"
            
            try? await Task.sleep(nanoseconds: UInt64(delaySeconds) * 1_000_000_000)
            
            do {
                let newStatus = try await api.getStatus()
                status = newStatus
                statusMessage = "Status updated!"
                return
            } catch {
                print("Status poll attempt \(attempt) failed: \(error)")
            }
        }
        
        statusMessage = "Status fetch timeout"
    }
    
    /// Refresh the current location from cloud
    func refreshLocation() async {
        isLoading = true
        statusMessage = "Refreshing..."
        
        do {
            let newLocation = try await api.getLocation()
            location = newLocation
            lastUpdateTime = dateFormatter.string(from: Date())
            errorMessage = nil
            isConnected = true
            statusMessage = nil
            print("✅ Refresh got: \(newLocation.latitude), \(newLocation.longitude)")
        } catch {
            print("❌ Refresh failed: \(error)")
            // Don't overwrite existing location on error
            if location == nil {
                errorMessage = "No location available"
            }
            statusMessage = nil
        }
        
        isLoading = false
    }
    
    /// Refresh the tracker status from cloud
    func refreshStatus() async {
        do {
            status = try await api.getStatus()
            errorMessage = nil
        } catch {
            // Status fetch failed - not critical
            print("Status fetch failed: \(error)")
        }
    }
    
    /// Start auto-refresh timer
    func startAutoRefresh(interval: TimeInterval = 30) {
        refreshTimer?.invalidate()
        refreshTimer = Timer.scheduledTimer(withTimeInterval: interval, repeats: true) { [weak self] _ in
            Task { @MainActor in
                await self?.refreshLocation()
                await self?.refreshStatus()
            }
        }
    }
    
    /// Stop auto-refresh timer
    func stopAutoRefresh() {
        refreshTimer?.invalidate()
        refreshTimer = nil
    }
    
    // MARK: - Computed Properties
    
    var hasLocation: Bool {
        location != nil
    }
    
    var locationCoordinateString: String {
        guard let loc = location else { return "Unknown" }
        return String(format: "%.6f, %.6f", loc.latitude, loc.longitude)
    }
}
