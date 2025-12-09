// storage.h - Location Persistence using ESP32 Preferences
// =======================================================================
// Provides non-volatile storage for location data using ESP32's built-in
// flash storage (Preferences library). Locations persist across reboots
// and power loss without requiring an SD card.
// =======================================================================

#ifndef STORAGE_H
#define STORAGE_H

#include <Arduino.h>
#include <Preferences.h>
#include "location.h"

// =======================================================================
// LocationStorage Class
// =======================================================================
// Manages persistent storage of LocationFix data in ESP32 flash memory
// =======================================================================

class LocationStorage {
public:
  // Constructor
  LocationStorage();
  
  // =======================================================================
  // Initialization
  // =======================================================================
  
  // Initialize storage system (call once in setup)
  // Returns: true if successful
  bool begin();
  
  // Check if storage is ready
  bool isReady() const { return _isReady; }
  
  // =======================================================================
  // Location Operations
  // =======================================================================
  
  // Save location to flash storage
  // Returns: true if saved successfully
  bool saveLocation(const LocationFix& location);
  
  // Load location from flash storage
  // Returns: LocationFix object (check isValid flag)
  LocationFix loadLocation();
  
  // Check if a saved location exists
  // Returns: true if valid location is stored
  bool hasLocation();
  
  // Clear saved location (delete from storage)
  void clearLocation();
  
  // =======================================================================
  // Statistics & Diagnostics
  // =======================================================================
  
  // Print storage status to Serial
  void printStatus();
  
  // Get last error message
  String getLastError() const { return _lastError; }

private:
  // =======================================================================
  // Private Members
  // =======================================================================
  
  Preferences _prefs;           // ESP32 Preferences object
  bool _isReady;                // Is storage initialized?
  String _lastError;            // Last error message
  
  // Storage namespace (like a "folder" in flash)
  static const char* NAMESPACE;
  
  // Storage keys (like "filenames" in the namespace)
  static const char* KEY_VALID;
  static const char* KEY_LAT;
  static const char* KEY_LON;
  static const char* KEY_ACC;
  static const char* KEY_TIME;
  static const char* KEY_SOURCE;
};

#endif // STORAGE_H