//
//  ContentView.swift
//  GPSTrackerApp
//
//  Main view with map, command controls, and integrated proximity finder
//  v3: Improved UI - No Cell, Online/Offline status, collapsible panel
//

import SwiftUI
import MapKit
import CoreLocation

struct ContentView: View {
    @StateObject private var viewModel = TrackerViewModel()
    @StateObject private var bleManager = BLEManager()
    @StateObject private var locationManager = UserLocationManager()
    @State private var isProximityModeActive = false
    @State private var recenterTrigger = 0  // Increments to trigger re-center
    
    var body: some View {
        NavigationStack {
            ZStack {
                // Map View with proximity overlay
                ProximityMapView(
                    trackerLocation: viewModel.location,
                    userLocation: locationManager.userLocation,
                    accuracy: viewModel.location?.accuracy ?? 0,
                    isProximityMode: isProximityModeActive,
                    proximityLevel: bleManager.currentProximity,
                    bleSignal: bleManager.smoothedRSSI,
                    recenterTrigger: recenterTrigger,
                    userHeading: locationManager.userHeading,
                    bearingToTracker: viewModel.location.map { locationManager.bearingTo($0.coordinate) } ?? 0
                )
                .ignoresSafeArea(edges: .top)
                
                // Bottom Panel - changes based on mode
                VStack {
                    Spacer()
                    
                    if isProximityModeActive {
                        // Compact panel for Find Nearby mode
                        CompactProximityPanel(
                            bleManager: bleManager,
                            isActive: $isProximityModeActive,
                            onRecenter: { recenterTrigger += 1 }
                        )
                        .transition(.move(edge: .bottom).combined(with: .opacity))
                    } else {
                        // Full control panel
                        ControlPanel(
                            viewModel: viewModel,
                            bleManager: bleManager,
                            isProximityMode: $isProximityModeActive
                        )
                        .transition(.move(edge: .bottom).combined(with: .opacity))
                    }
                }
                .animation(.easeInOut(duration: 0.3), value: isProximityModeActive)
                .padding()
            }
            .navigationTitle("GPS Tracker")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Button {
                        Task {
                            await viewModel.refreshLocation()
                            await viewModel.refreshStatus()
                        }
                    } label: {
                        Image(systemName: "arrow.clockwise")
                    }
                    .disabled(viewModel.isLoading)
                }
                
                ToolbarItem(placement: .topBarLeading) {
                    DeviceStatusView(viewModel: viewModel)
                }
            }
        }
        .task {
            await viewModel.checkConnection()
            await viewModel.refreshLocation()
            await viewModel.refreshStatus()
        }
        .onChange(of: isProximityModeActive) { _, newValue in
            if newValue {
                // Start BLE scanning and location updates
                if viewModel.status?.bleActive != true {
                    Task {
                        viewModel.isLoading = true
                        viewModel.lastCommand = "BLE_START"
                        
                        await viewModel.sendBLECommandQuick("BLE_START")
                        
                        if let currentStatus = viewModel.status {
                            viewModel.status = TrackerStatus(
                                battery: currentStatus.battery,
                                signal: currentStatus.signal,
                                bleActive: true,
                                updatedAt: currentStatus.updatedAt,
                                timestamp: currentStatus.timestamp
                            )
                        }
                        
                        // Wait until tracker is found OR timeout
                        let startTime = Date()
                        let timeout: TimeInterval = 60
                        
                        while bleManager.discoveredTracker == nil {
                            if Date().timeIntervalSince(startTime) > timeout {
                                break
                            }
                            try? await Task.sleep(nanoseconds: 500_000_000)
                        }
                        
                        viewModel.isLoading = false
                        viewModel.lastCommand = nil
                    }
                }
                bleManager.startScanning()
                locationManager.startUpdating()
            } else {
                bleManager.stopScanning()
                locationManager.stopUpdating()
            }
        }
    }
}

// MARK: - Device Status View (Online/Offline)

struct DeviceStatusView: View {
    @ObservedObject var viewModel: TrackerViewModel
    
    var body: some View {
        HStack(spacing: 4) {
            Circle()
                .fill(statusColor)
                .frame(width: 8, height: 8)
            Text(statusText)
                .font(.caption)
                .foregroundStyle(statusColor)
        }
    }
    
    private var isOnline: Bool {
        // Check if we've heard from device recently (within 2 minutes)
        guard let status = viewModel.status,
              let updatedAt = status.updatedAt else {
            return viewModel.isConnected // Fallback to cloud connection status
        }
        
        // Parse the timestamp
        let formatter = ISO8601DateFormatter()
        formatter.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
        
        if let date = formatter.date(from: updatedAt) {
            let age = Date().timeIntervalSince(date)
            return age < 120 // Online if updated within 2 minutes
        }
        
        return viewModel.isConnected
    }
    
    private var statusColor: Color {
        if !viewModel.isConnected {
            return .red // No cloud connection
        }
        return isOnline ? .green : .orange
    }
    
    private var statusText: String {
        if !viewModel.isConnected {
            return "Offline"
        }
        return isOnline ? "Online" : "Standby"
    }
}

// MARK: - User Location Manager

class UserLocationManager: NSObject, ObservableObject, CLLocationManagerDelegate {
    @Published var userLocation: CLLocationCoordinate2D?
    @Published var userHeading: Double = 0  // Compass heading in degrees (0 = North)
    @Published var isAuthorized = false
    
    private let manager = CLLocationManager()
    
    override init() {
        super.init()
        manager.delegate = self
        manager.desiredAccuracy = kCLLocationAccuracyBest
        manager.headingFilter = 5  // Update when heading changes by 5 degrees
    }
    
    func startUpdating() {
        manager.requestWhenInUseAuthorization()
        manager.startUpdatingLocation()
        
        // Start compass/heading updates
        if CLLocationManager.headingAvailable() {
            manager.startUpdatingHeading()
        }
    }
    
    func stopUpdating() {
        manager.stopUpdatingLocation()
        manager.stopUpdatingHeading()
    }
    
    func locationManager(_ manager: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
        userLocation = locations.last?.coordinate
    }
    
    func locationManager(_ manager: CLLocationManager, didUpdateHeading newHeading: CLHeading) {
        // Use true heading if available, otherwise magnetic
        if newHeading.trueHeading >= 0 {
            userHeading = newHeading.trueHeading
        } else {
            userHeading = newHeading.magneticHeading
        }
    }
    
    func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
        isAuthorized = manager.authorizationStatus == .authorizedWhenInUse ||
                       manager.authorizationStatus == .authorizedAlways
    }
    
    /// Calculate bearing from user to a target coordinate
    func bearingTo(_ target: CLLocationCoordinate2D) -> Double {
        guard let user = userLocation else { return 0 }
        
        let lat1 = user.latitude.degreesToRadians
        let lon1 = user.longitude.degreesToRadians
        let lat2 = target.latitude.degreesToRadians
        let lon2 = target.longitude.degreesToRadians
        
        let dLon = lon2 - lon1
        
        let y = sin(dLon) * cos(lat2)
        let x = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dLon)
        
        let bearing = atan2(y, x).radiansToDegrees
        
        return (bearing + 360).truncatingRemainder(dividingBy: 360)
    }
}

// MARK: - Degree/Radian Conversion

extension Double {
    var degreesToRadians: Double { self * .pi / 180 }
    var radiansToDegrees: Double { self * 180 / .pi }
}

// MARK: - Proximity Map View

struct ProximityMapView: View {
    let trackerLocation: TrackerLocation?
    let userLocation: CLLocationCoordinate2D?
    let accuracy: Double
    let isProximityMode: Bool
    let proximityLevel: ProximityLevel
    let bleSignal: Int
    let recenterTrigger: Int
    let userHeading: Double      // Which way phone is facing (compass)
    let bearingToTracker: Double // Which way to the tracker
    
    @State private var position: MapCameraPosition = .automatic
    
    var body: some View {
        Map(position: $position, interactionModes: .all) {
            // Tracker location marker
            if let location = trackerLocation {
                // Accuracy circle for tracker
                MapCircle(center: location.coordinate, radius: accuracy)
                    .foregroundStyle(.blue.opacity(0.15))
                    .stroke(.blue, lineWidth: 2)
                
                // Tracker pin
                Annotation("Tracker", coordinate: location.coordinate) {
                    TrackerMarker()
                }
            }
            
            // User location with proximity indicator (when in find mode)
            if isProximityMode, let userLoc = userLocation {
                // Proximity ring around user
                MapCircle(center: userLoc, radius: proximityRadius)
                    .foregroundStyle(proximityLevel.color.opacity(0.2))
                    .stroke(proximityLevel.color, lineWidth: 3)
                
                // User marker with direction indicators
                Annotation("You", coordinate: userLoc) {
                    DirectionalUserMarker(
                        proximityLevel: proximityLevel,
                        userHeading: userHeading,
                        bearingToTracker: bearingToTracker
                    )
                }
            }
            
            // Line from user to tracker (when in proximity mode)
            if isProximityMode,
               let userLoc = userLocation,
               let trackerLoc = trackerLocation?.coordinate {
                MapPolyline(coordinates: [userLoc, trackerLoc])
                    .stroke(proximityLevel.color.opacity(0.6), lineWidth: 2)
            }
        }
        .mapStyle(.standard(elevation: .realistic))
        .onChange(of: trackerLocation?.coordinate.latitude) { _, _ in
            if !isProximityMode {
                updateCameraPosition()
            }
        }
        .onChange(of: recenterTrigger) { _, _ in
            // Triggered every time Center button is tapped
            updateCameraForProximity()
        }
        .onChange(of: isProximityMode) { _, newValue in
            if newValue {
                // Auto-center when entering Find Nearby mode
                updateCameraForProximity()
            }
        }
        .onAppear {
            updateCameraPosition()
        }
    }
    
    private var proximityRadius: Double {
        switch proximityLevel {
        case .immediate: return 5
        case .near: return 15
        case .medium: return 30
        case .far: return 50
        case .unknown: return 100
        }
    }
    
    private func updateCameraPosition() {
        if let location = trackerLocation {
            withAnimation {
                position = .region(MKCoordinateRegion(
                    center: location.coordinate,
                    latitudinalMeters: max(accuracy * 4, 500),
                    longitudinalMeters: max(accuracy * 4, 500)
                ))
            }
        }
    }
    
    private func updateCameraForProximity() {
        if let userLoc = userLocation, let trackerLoc = trackerLocation?.coordinate {
            let centerLat = (userLoc.latitude + trackerLoc.latitude) / 2
            let centerLon = (userLoc.longitude + trackerLoc.longitude) / 2
            
            let latDelta = abs(userLoc.latitude - trackerLoc.latitude) * 1.5 + 0.002
            let lonDelta = abs(userLoc.longitude - trackerLoc.longitude) * 1.5 + 0.002
            
            withAnimation {
                position = .region(MKCoordinateRegion(
                    center: CLLocationCoordinate2D(latitude: centerLat, longitude: centerLon),
                    span: MKCoordinateSpan(latitudeDelta: latDelta, longitudeDelta: lonDelta)
                ))
            }
        } else if let userLoc = userLocation {
            withAnimation {
                position = .region(MKCoordinateRegion(
                    center: userLoc,
                    latitudinalMeters: 200,
                    longitudinalMeters: 200
                ))
            }
        }
    }
}

// MARK: - Tracker Marker

struct TrackerMarker: View {
    var body: some View {
        VStack(spacing: 0) {
            ZStack {
                Circle()
                    .fill(.red.gradient)
                    .frame(width: 30, height: 30)
                
                Image(systemName: "mappin")
                    .foregroundStyle(.white)
                    .font(.system(size: 16, weight: .bold))
            }
            
            Triangle()
                .fill(.red)
                .frame(width: 12, height: 10)
                .offset(y: -2)
        }
        .shadow(radius: 3)
    }
}

// MARK: - Triangle Shape for Pin

struct Triangle: Shape {
    func path(in rect: CGRect) -> Path {
        var path = Path()
        path.move(to: CGPoint(x: rect.midX, y: rect.maxY))
        path.addLine(to: CGPoint(x: rect.minX, y: rect.minY))
        path.addLine(to: CGPoint(x: rect.maxX, y: rect.minY))
        path.closeSubpath()
        return path
    }
}

// MARK: - User Proximity Marker

struct UserProximityMarker: View {
    let proximityLevel: ProximityLevel
    @State private var isPulsing = false
    
    var body: some View {
        ZStack {
            Circle()
                .stroke(proximityLevel.color, lineWidth: 2)
                .frame(width: 44, height: 44)
                .scaleEffect(isPulsing ? 1.3 : 1.0)
                .opacity(isPulsing ? 0.0 : 0.7)
                .animation(
                    .easeInOut(duration: 1.0).repeatForever(autoreverses: false),
                    value: isPulsing
                )
            
            Circle()
                .fill(proximityLevel.color.gradient)
                .frame(width: 30, height: 30)
                .shadow(color: proximityLevel.color.opacity(0.5), radius: 5)
            
            Image(systemName: "person.fill")
                .foregroundStyle(.white)
                .font(.system(size: 14))
        }
        .onAppear {
            isPulsing = true
        }
    }
}

// MARK: - Directional User Marker (with compass and direction arrow)

struct DirectionalUserMarker: View {
    let proximityLevel: ProximityLevel
    let userHeading: Double      // Which way phone is facing (0 = North)
    let bearingToTracker: Double // Not used in simplified version
    
    @State private var isPulsing = false
    
    var body: some View {
        ZStack {
            // Outer pulsing ring
            Circle()
                .stroke(proximityLevel.color, lineWidth: 2)
                .frame(width: 50, height: 50)
                .scaleEffect(isPulsing ? 1.3 : 1.0)
                .opacity(isPulsing ? 0.0 : 0.7)
                .animation(
                    .easeInOut(duration: 1.0).repeatForever(autoreverses: false),
                    value: isPulsing
                )
            
            // Direction arrow - shows which way phone is FACING
            // User turns until this arrow points at the tracker pin
            Image(systemName: "location.north.fill")
                .font(.system(size: 40))
                .foregroundStyle(proximityLevel.color.gradient)
                .rotationEffect(.degrees(userHeading))  // Rotates with compass
                .shadow(color: proximityLevel.color.opacity(0.5), radius: 3)
        }
        .onAppear {
            isPulsing = true
        }
    }
}

// MARK: - Heading Cone Shape (shows phone facing direction)

struct HeadingCone: Shape {
    func path(in rect: CGRect) -> Path {
        var path = Path()
        let center = CGPoint(x: rect.midX, y: rect.midY)
        let radius = min(rect.width, rect.height) / 2
        
        // Draw a 60-degree cone pointing up (North when not rotated)
        path.move(to: center)
        path.addArc(
            center: center,
            radius: radius,
            startAngle: .degrees(-120),  // 60 degrees left of up
            endAngle: .degrees(-60),     // 60 degrees right of up
            clockwise: false
        )
        path.closeSubpath()
        
        return path
    }
}

// MARK: - Direction Arrow Shape (points to tracker)

struct DirectionArrow: Shape {
    func path(in rect: CGRect) -> Path {
        var path = Path()
        
        // Arrow pointing up
        let midX = rect.midX
        let topY = rect.minY
        let bottomY = rect.maxY
        let width = rect.width * 0.4
        
        // Arrow head
        path.move(to: CGPoint(x: midX, y: topY))
        path.addLine(to: CGPoint(x: midX - width, y: bottomY * 0.6))
        path.addLine(to: CGPoint(x: midX - width * 0.3, y: bottomY * 0.6))
        path.addLine(to: CGPoint(x: midX - width * 0.3, y: bottomY))
        path.addLine(to: CGPoint(x: midX + width * 0.3, y: bottomY))
        path.addLine(to: CGPoint(x: midX + width * 0.3, y: bottomY * 0.6))
        path.addLine(to: CGPoint(x: midX + width, y: bottomY * 0.6))
        path.closeSubpath()
        
        return path
    }
}

// MARK: - Compact Proximity Panel (Find Nearby Mode)

struct CompactProximityPanel: View {
    @ObservedObject var bleManager: BLEManager
    @Binding var isActive: Bool
    var onRecenter: () -> Void
    
    var body: some View {
        VStack(spacing: 12) {
            // Proximity indicator bar
            HStack(spacing: 16) {
                // Status dot + text
                HStack(spacing: 8) {
                    Circle()
                        .fill(bleManager.currentProximity.color)
                        .frame(width: 14, height: 14)
                    
                    Text(bleManager.currentProximity.rawValue)
                        .font(.headline)
                        .fontWeight(.semibold)
                }
                
                Spacer()
                
                // Signal bars + dBm
                if bleManager.discoveredTracker != nil {
                    HStack(spacing: 6) {
                        SignalBars(strength: bleManager.discoveredTracker?.signalPercentage ?? 0)
                        
                        Text("\(bleManager.smoothedRSSI) dBm")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        
                        if let distance = estimatedDistance {
                            Text("•")
                                .foregroundStyle(.secondary)
                            Text(distance)
                                .font(.caption)
                                .fontWeight(.medium)
                        }
                    }
                } else {
                    HStack(spacing: 4) {
                        ProgressView()
                            .scaleEffect(0.8)
                        Text("Searching...")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                }
            }
            
            // Action buttons
            HStack(spacing: 12) {
                // Haptic toggle button
                Button {
                    bleManager.hapticsEnabled.toggle()
                    if !bleManager.hapticsEnabled {
                        HapticManager.shared.stopHaptics()
                    } else if bleManager.discoveredTracker != nil {
                        HapticManager.shared.startHaptics(for: bleManager.currentProximity)
                    }
                } label: {
                    Image(systemName: bleManager.hapticsEnabled ? "iphone.radiowaves.left.and.right" : "iphone.slash")
                        .font(.subheadline)
                        .foregroundStyle(bleManager.hapticsEnabled ? .green : .gray)
                        .padding(.horizontal, 12)
                        .padding(.vertical, 10)
                        .background(bleManager.hapticsEnabled ? Color.green.opacity(0.1) : Color.gray.opacity(0.1))
                        .clipShape(RoundedRectangle(cornerRadius: 10))
                }
                
                // Re-center button
                Button {
                    onRecenter()
                } label: {
                    HStack {
                        Image(systemName: "location.viewfinder")
                        Text("Center")
                    }
                    .font(.subheadline)
                    .fontWeight(.medium)
                    .foregroundStyle(.blue)
                    .padding(.horizontal, 16)
                    .padding(.vertical, 10)
                    .background(Color.blue.opacity(0.1))
                    .clipShape(RoundedRectangle(cornerRadius: 10))
                }
                
                // Stop button
                Button {
                    isActive = false
                } label: {
                    HStack {
                        Image(systemName: "xmark")
                        Text("Stop")
                    }
                    .font(.subheadline)
                    .fontWeight(.medium)
                    .foregroundStyle(.white)
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 10)
                    .background(Color.red.gradient)
                    .clipShape(RoundedRectangle(cornerRadius: 10))
                }
            }
        }
        .padding()
        .background(.ultraThinMaterial)
        .clipShape(RoundedRectangle(cornerRadius: 16))
        .shadow(radius: 10)
    }
    
    private var estimatedDistance: String? {
        guard bleManager.discoveredTracker != nil else { return nil }
        
        let rssi = bleManager.smoothedRSSI
        if rssi >= -50 { return "<1m" }
        if rssi >= -60 { return "1-3m" }
        if rssi >= -70 { return "3-7m" }
        if rssi >= -80 { return "7-15m" }
        if rssi >= -90 { return "15-30m" }
        return ">30m"
    }
}

// MARK: - Signal Bars

struct SignalBars: View {
    let strength: Double
    
    var body: some View {
        HStack(spacing: 2) {
            ForEach(0..<4) { i in
                RoundedRectangle(cornerRadius: 1)
                    .fill(barColor(for: i))
                    .frame(width: 4, height: CGFloat(6 + i * 3))
            }
        }
    }
    
    private func barColor(for index: Int) -> Color {
        let threshold = Double(index + 1) * 25
        return strength >= threshold ? .green : .gray.opacity(0.3)
    }
}

// MARK: - Control Panel (Normal Mode)

struct ControlPanel: View {
    @ObservedObject var viewModel: TrackerViewModel
    @ObservedObject var bleManager: BLEManager
    @Binding var isProximityMode: Bool
    
    private var bleIsActive: Bool {
        viewModel.status?.bleActive == true
    }
    
    private var bleButtonTitle: String {
        bleIsActive ? "BLE ●" : "BLE ○"
    }
    
    private var bleButtonColor: Color {
        bleIsActive ? .green : .gray
    }
    
    var body: some View {
        VStack(spacing: 14) {
            // Location Info - Compact
            if let location = viewModel.location {
                CompactLocationView(location: location)
            } else {
                Text("No location data yet")
                    .foregroundStyle(.secondary)
                    .padding(.vertical, 8)
            }
            
            Divider()
            
            // Command Buttons Row (No Cell!)
            HStack(spacing: 16) {
                CommandButton(
                    title: "WiFi",
                    icon: "wifi",
                    color: .blue,
                    isLoading: viewModel.isLoading && viewModel.lastCommand == "WIFI"
                ) {
                    Task { await viewModel.sendCommand("WIFI") }
                }
                
                CommandButton(
                    title: bleButtonTitle,
                    icon: "dot.radiowaves.left.and.right",
                    color: bleButtonColor,
                    isLoading: viewModel.isLoading && (viewModel.lastCommand == "BLE_START" || viewModel.lastCommand == "BLE_STOP")
                ) {
                    Task {
                        if bleIsActive {
                            if isProximityMode {
                                isProximityMode = false
                            }
                            bleManager.stopScanning()
                            await viewModel.sendCommand("BLE_STOP")
                        } else {
                            await viewModel.sendCommand("BLE_START")
                        }
                    }
                }
                
                CommandButton(
                    title: "Status",
                    icon: "info.circle",
                    color: .purple,
                    isLoading: viewModel.isLoading && viewModel.lastCommand == "STATUS"
                ) {
                    Task { await viewModel.sendCommand("STATUS") }
                }
            }
            
            // Find Nearby Button
            Button {
                isProximityMode = true
            } label: {
                HStack {
                    Image(systemName: "location.viewfinder")
                    Text("Find Nearby")
                }
                .font(.headline)
                .foregroundStyle(.white)
                .frame(maxWidth: .infinity)
                .padding(.vertical, 12)
                .background(Color.indigo.gradient)
                .clipShape(RoundedRectangle(cornerRadius: 12))
            }
            
            // Status Bar
            if let status = viewModel.status {
                CompactStatusBar(status: status)
            }
            
            // Status Message
            if let statusMsg = viewModel.statusMessage {
                Text(statusMsg)
                    .font(.caption)
                    .foregroundStyle(.blue)
                    .multilineTextAlignment(.center)
            }
            
            // Error Message
            if let error = viewModel.errorMessage, viewModel.statusMessage == nil {
                Text(error)
                    .font(.caption)
                    .foregroundStyle(.red)
                    .multilineTextAlignment(.center)
            }
            
            // Last Update Time
            if let lastUpdate = viewModel.lastUpdateTime {
                Text("Updated: \(lastUpdate)")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }
        }
        .padding()
        .background(.ultraThinMaterial)
        .clipShape(RoundedRectangle(cornerRadius: 20))
        .shadow(radius: 10)
    }
}

// MARK: - Compact Location View

struct CompactLocationView: View {
    let location: TrackerLocation
    
    var body: some View {
        HStack {
            // Coordinates
            VStack(alignment: .leading, spacing: 2) {
                Text(String(format: "%.5f, %.5f", location.latitude, location.longitude))
                    .font(.system(.subheadline, design: .monospaced))
            }
            
            Spacer()
            
            // Source + Accuracy
            HStack(spacing: 8) {
                // Source badge
                HStack(spacing: 4) {
                    Image(systemName: location.source == "WIFI" ? "wifi" : "antenna.radiowaves.left.and.right")
                        .font(.caption)
                    Text(location.source)
                        .font(.caption)
                        .fontWeight(.medium)
                }
                .foregroundStyle(.white)
                .padding(.horizontal, 8)
                .padding(.vertical, 4)
                .background(location.source == "WIFI" ? Color.blue : Color.green)
                .clipShape(Capsule())
                
                // Accuracy
                HStack(spacing: 2) {
                    Circle()
                        .fill(qualityColor)
                        .frame(width: 6, height: 6)
                    Text("±\(location.formattedAccuracy)")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
            }
        }
    }
    
    var qualityColor: Color {
        switch location.qualityColor {
        case "green": return .green
        case "blue": return .blue
        case "orange": return .orange
        default: return .red
        }
    }
}

// MARK: - Compact Status Bar

struct CompactStatusBar: View {
    let status: TrackerStatus
    
    var body: some View {
        HStack(spacing: 16) {
            // Battery
            HStack(spacing: 4) {
                Image(systemName: batteryIcon)
                    .foregroundStyle(batteryColor)
                    .font(.caption)
                Text(status.batteryPercentage)
                    .font(.caption)
            }
            
            // Signal
            HStack(spacing: 4) {
                Image(systemName: "cellularbars")
                    .foregroundStyle(signalColor)
                    .font(.caption)
                Text("\(status.signal ?? 0)/31")
                    .font(.caption)
            }
            
            // BLE Status
            HStack(spacing: 4) {
                Circle()
                    .fill(status.bleActive == true ? Color.green : Color.gray)
                    .frame(width: 6, height: 6)
                Text(status.bleActive == true ? "BLE On" : "BLE Off")
                    .font(.caption)
            }
        }
        .padding(.vertical, 6)
        .padding(.horizontal, 12)
        .background(Color(.systemGray6))
        .clipShape(Capsule())
    }
    
    var batteryIcon: String {
        guard let battery = status.battery else { return "battery.0" }
        if battery > 75 { return "battery.100" }
        if battery > 50 { return "battery.75" }
        if battery > 25 { return "battery.50" }
        return "battery.25"
    }
    
    var batteryColor: Color {
        guard let battery = status.battery else { return .gray }
        if battery > 50 { return .green }
        if battery > 20 { return .orange }
        return .red
    }
    
    var signalColor: Color {
        guard let signal = status.signal else { return .gray }
        if signal > 20 { return .green }
        if signal > 10 { return .orange }
        return .red
    }
}

// MARK: - Command Button

struct CommandButton: View {
    let title: String
    let icon: String
    let color: Color
    let isLoading: Bool
    let action: () -> Void
    
    var body: some View {
        Button(action: action) {
            VStack(spacing: 6) {
                ZStack {
                    Circle()
                        .fill(color.gradient)
                        .frame(width: 50, height: 50)
                    
                    if isLoading {
                        ProgressView()
                            .tint(.white)
                    } else {
                        Image(systemName: icon)
                            .font(.system(size: 20))
                            .foregroundStyle(.white)
                    }
                }
                
                Text(title)
                    .font(.caption)
                    .fontWeight(.medium)
            }
        }
        .disabled(isLoading)
    }
}

// MARK: - Preview

#Preview {
    ContentView()
}
