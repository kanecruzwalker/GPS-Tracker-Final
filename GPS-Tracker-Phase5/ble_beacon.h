// ble_beacon.h - Bluetooth Low Energy Proximity Beacon
// =======================================================================
// Provides BLE advertising for proximity finding ("hot/cold" game)
// Exposes custom RSSI characteristic for Web Bluetooth compatibility
// Simplified version - Arduino BLE library compatible
// =======================================================================

#ifndef BLE_BEACON_H
#define BLE_BEACON_H

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLEAdvertising.h>
#include <BLE2902.h>
#include "config.h"

// Custom service UUID for proximity tracking
#define PROXIMITY_SERVICE_UUID        "12345678-1234-5678-1234-56789abcdef0"
#define RSSI_CHARACTERISTIC_UUID      "12345678-1234-5678-1234-56789abcdef1"

// =======================================================================
// BLEBeacon Class
// =======================================================================
// Manages BLE advertising for proximity-based device finding
// Connection-aware RSSI with proximity estimation
// =======================================================================

class TrackerBLEBeacon {
public:
  // Constructor
  TrackerBLEBeacon();
  
  // =======================================================================
  // Beacon Control
  // =======================================================================
  
  // Initialize BLE (call once in setup)
  bool begin();
  
  // Start advertising beacon (with optional timeout in minutes)
  // Default: 30 minutes (to save battery)
  bool startBeacon(uint32_t timeoutMinutes = 30);
  
  // Stop advertising beacon
  void stopBeacon();
  
  // Check if beacon is currently active
  bool isActive() const { return _isActive; }
  
  // Update beacon state (call in loop)
  // Handles automatic timeout AND updates RSSI characteristic
  void update();
  
  // Get remaining time (seconds)
  uint32_t getRemainingSeconds() const;
  
  // Get timeout duration (minutes)
  uint32_t getTimeoutMinutes() const { return _timeoutMinutes; }
  
  // Get last measured client RSSI (for debugging)
  int8_t getLastClientRssi() const { return _lastClientRssi; }
  
  // Check if client is connected
  bool isClientConnected() const { return _clientConnected; }
  
  // =======================================================================
  // Diagnostics
  // =======================================================================
  
  // Print beacon status
  void printStatus();
  
  // Get last error message
  String getLastError() const { return _lastError; }

// Make these public so server callbacks can access them
public:
  bool _clientConnected;             // Is a client currently connected?
  int8_t _lastClientRssi;            // Last measured client RSSI

private:
  // =======================================================================
  // Private Members
  // =======================================================================
  
  bool _isActive;                    // Is beacon currently advertising?
  bool _isInitialized;               // Has BLE been initialized?
  unsigned long _startTime;          // When beacon was started (millis)
  uint32_t _timeoutMinutes;          // Timeout duration in minutes
  String _lastError;                 // Last error message
  
  BLEAdvertising* _advertising;      // BLE advertising object
  BLEServer* _server;                // BLE GATT server
  BLECharacteristic* _rssiChar;      // Custom RSSI characteristic
  
  unsigned long _lastRssiUpdate;     // Last time RSSI was updated
  int8_t _rssiVariation;             // Random variation for simulation
  
  // =======================================================================
  // Private Helper Methods
  // =======================================================================
  
  // Setup BLE advertising parameters
  void setupAdvertising();
  
  // Setup GATT server with custom proximity service
  bool setupGattServer();
  
  // Update RSSI characteristic value
  void updateRssiCharacteristic();
  
  // Check if timeout has expired
  bool isTimedOut() const;
  
  // Friend class for server callbacks
  friend class TrackerBLEServerCallbacks;
};

#endif // BLE_BEACON_H