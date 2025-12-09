//
//  ProximityFinderView.swift
//  GPSTrackerApp
//
//  "Find My" style proximity finder using BLE signal strength
//

import SwiftUI

struct ProximityFinderView: View {
    @StateObject private var bleManager = BLEManager()
    @Environment(\.dismiss) private var dismiss
    
    var body: some View {
        NavigationStack {
            ZStack {
                // Background gradient based on proximity
                backgroundGradient
                    .ignoresSafeArea()
                
                VStack(spacing: 30) {
                    // Status Header
                    statusHeader
                    
                    Spacer()
                    
                    // Main Signal Display
                    signalDisplay
                    
                    Spacer()
                    
                    // Signal Strength Bar
                    signalStrengthBar
                    
                    // RSSI Value (debug)
                    rssiDebugInfo
                    
                    Spacer()
                    
                    // Control Button
                    controlButton
                }
                .padding()
            }
            .navigationTitle("Find Tracker")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Button("Done") {
                        bleManager.stopScanning()
                        dismiss()
                    }
                }
            }
        }
        .onDisappear {
            bleManager.stopScanning()
        }
    }
    
    // MARK: - Background
    
    private var backgroundGradient: some View {
        LinearGradient(
            colors: [
                bleManager.currentProximity.color.opacity(0.3),
                bleManager.currentProximity.color.opacity(0.1),
                Color(.systemBackground)
            ],
            startPoint: .top,
            endPoint: .bottom
        )
        .animation(.easeInOut(duration: 0.5), value: bleManager.currentProximity)
    }
    
    // MARK: - Status Header
    
    private var statusHeader: some View {
        VStack(spacing: 8) {
            // Bluetooth Status
            HStack {
                Image(systemName: bleManager.isBluetoothOn ? "bluetooth" : "bluetooth.slash")
                    .foregroundStyle(bleManager.isBluetoothOn ? .blue : .red)
                Text(bleManager.isBluetoothOn ? "Bluetooth Ready" : "Bluetooth Off")
                    .font(.subheadline)
            }
            
            // Scanning Status
            if bleManager.isScanning {
                HStack {
                    ProgressView()
                        .scaleEffect(0.8)
                    Text("Scanning for tracker...")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
            }
            
            // Error Message
            if let error = bleManager.errorMessage {
                Text(error)
                    .font(.caption)
                    .foregroundStyle(.red)
                    .multilineTextAlignment(.center)
            }
        }
    }
    
    // MARK: - Signal Display
    
    private var signalDisplay: some View {
        VStack(spacing: 20) {
            // Large Proximity Icon
            ZStack {
                // Pulsing circles
                if bleManager.discoveredTracker != nil {
                    ForEach(0..<3) { i in
                        Circle()
                            .stroke(bleManager.currentProximity.color.opacity(0.3), lineWidth: 2)
                            .frame(width: CGFloat(150 + i * 40), height: CGFloat(150 + i * 40))
                            .scaleEffect(bleManager.isScanning ? 1.1 : 1.0)
                            .animation(
                                .easeInOut(duration: 1.5)
                                .repeatForever(autoreverses: true)
                                .delay(Double(i) * 0.2),
                                value: bleManager.isScanning
                            )
                    }
                }
                
                // Main circle
                Circle()
                    .fill(bleManager.currentProximity.color.gradient)
                    .frame(width: 150, height: 150)
                    .shadow(color: bleManager.currentProximity.color.opacity(0.5), radius: 20)
                
                // Icon
                Image(systemName: bleManager.currentProximity.icon)
                    .font(.system(size: 60))
                    .foregroundStyle(.white)
            }
            
            // Proximity Text
            Text(bleManager.currentProximity.rawValue)
                .font(.largeTitle)
                .fontWeight(.bold)
                .foregroundStyle(bleManager.currentProximity.color)
                .animation(.easeInOut, value: bleManager.currentProximity)
            
            // Device Name
            if let tracker = bleManager.discoveredTracker {
                Text(tracker.name)
                    .font(.headline)
                    .foregroundStyle(.secondary)
            } else if bleManager.isScanning {
                Text("Looking for GPS-Tracker...")
                    .font(.headline)
                    .foregroundStyle(.secondary)
            } else {
                Text("Tap Start to begin")
                    .font(.headline)
                    .foregroundStyle(.secondary)
            }
        }
    }
    
    // MARK: - Signal Strength Bar
    
    private var signalStrengthBar: some View {
        VStack(spacing: 8) {
            Text("Signal Strength")
                .font(.caption)
                .foregroundStyle(.secondary)
            
            GeometryReader { geometry in
                ZStack(alignment: .leading) {
                    // Background
                    RoundedRectangle(cornerRadius: 10)
                        .fill(Color(.systemGray5))
                    
                    // Signal bar
                    RoundedRectangle(cornerRadius: 10)
                        .fill(
                            LinearGradient(
                                colors: [.blue, .green, .yellow, .orange, .red].reversed(),
                                startPoint: .leading,
                                endPoint: .trailing
                            )
                        )
                        .frame(width: geometry.size.width * (bleManager.discoveredTracker?.signalPercentage ?? 0) / 100)
                        .animation(.easeInOut(duration: 0.3), value: bleManager.discoveredTracker?.signalPercentage)
                }
            }
            .frame(height: 20)
            
            // Labels
            HStack {
                Text("Weak")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
                Spacer()
                Text("Strong")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }
        }
        .padding(.horizontal)
    }
    
    // MARK: - RSSI Debug Info
    
    private var rssiDebugInfo: some View {
        VStack(spacing: 4) {
            if let tracker = bleManager.discoveredTracker {
                HStack(spacing: 20) {
                    VStack {
                        Text("Current")
                            .font(.caption2)
                            .foregroundStyle(.secondary)
                        Text("\(tracker.rssi) dBm")
                            .font(.system(.body, design: .monospaced))
                    }
                    
                    VStack {
                        Text("Average")
                            .font(.caption2)
                            .foregroundStyle(.secondary)
                        Text("\(bleManager.smoothedRSSI) dBm")
                            .font(.system(.body, design: .monospaced))
                    }
                    
                    VStack {
                        Text("Signal")
                            .font(.caption2)
                            .foregroundStyle(.secondary)
                        Text("\(Int(tracker.signalPercentage))%")
                            .font(.system(.body, design: .monospaced))
                    }
                }
                .padding()
                .background(Color(.systemGray6))
                .clipShape(RoundedRectangle(cornerRadius: 10))
            }
        }
    }
    
    // MARK: - Control Button
    
    private var controlButton: some View {
        Button {
            if bleManager.isScanning {
                bleManager.stopScanning()
            } else {
                bleManager.startScanning()
            }
        } label: {
            HStack {
                Image(systemName: bleManager.isScanning ? "stop.fill" : "antenna.radiowaves.left.and.right")
                Text(bleManager.isScanning ? "Stop Scanning" : "Start Scanning")
            }
            .font(.headline)
            .foregroundStyle(.white)
            .frame(maxWidth: .infinity)
            .padding()
            .background(bleManager.isScanning ? Color.red : Color.blue)
            .clipShape(RoundedRectangle(cornerRadius: 15))
        }
        .disabled(!bleManager.isBluetoothOn)
        .opacity(bleManager.isBluetoothOn ? 1.0 : 0.5)
    }
}

// MARK: - Preview

#Preview {
    ProximityFinderView()
}
