// storage.cpp - Location Persistence Implementation
// =======================================================================
// Implements persistent storage using ESP32 Preferences library
// Storage survives power loss, reboots, and firmware updates
// =======================================================================

#include "storage.h"

// =======================================================================
// Constants
// =======================================================================

// Namespace for Preferences (max 15 chars)
const char* LocationStorage::NAMESPACE = "gps-tracker";

// Storage keys
const char* LocationStorage::KEY_VALID  = "valid";
const char* LocationStorage::KEY_LAT    = "lat";
const char* LocationStorage::KEY_LON    = "lon";
const char* LocationStorage::KEY_ACC    = "acc";
const char* LocationStorage::KEY_TIME   = "time";
const char* LocationStorage::KEY_SOURCE = "src";

// =======================================================================
// Constructor
// =======================================================================

LocationStorage::LocationStorage()
  : _isReady(false)
  , _lastError("")
{
}

// =======================================================================
// Initialization
// =======================================================================

bool LocationStorage::begin() {
  Serial.println(F("[STORAGE] Initializing flash storage..."));
  
  // Preferences library handles all the low-level flash operations
  // We just need to use it!
  
  _isReady = true;
  Serial.println(F("[STORAGE] ✓ Ready"));
  
  // Check if we have a saved location
  if (hasLocation()) {
    LocationFix saved = loadLocation();
    Serial.println(F("[STORAGE] ✓ Found saved location:"));
    Serial.print(F("  Source: ")); Serial.println(saved.source);
    Serial.print(F("  Lat: ")); Serial.println(saved.latitude, 6);
    Serial.print(F("  Lon: ")); Serial.println(saved.longitude, 6);
    Serial.print(F("  Accuracy: ")); Serial.print(saved.accuracy); Serial.println(F("m"));
  } else {
    Serial.println(F("[STORAGE] No saved location yet"));
  }
  
  return true;
}

// =======================================================================
// Location Operations
// =======================================================================

bool LocationStorage::saveLocation(const LocationFix& location) {
  if (!_isReady) {
    _lastError = "Storage not initialized";
    Serial.println(F("[STORAGE] ✗ Not initialized"));
    return false;
  }
  
  if (!location.isValid) {
    _lastError = "Invalid location";
    Serial.println(F("[STORAGE] ✗ Cannot save invalid location"));
    return false;
  }
  
  Serial.println(F("[STORAGE] Saving location to flash..."));
  
  // Open Preferences in read-write mode
  // false = read-write mode (true would be read-only)
  if (!_prefs.begin(NAMESPACE, false)) {
    _lastError = "Failed to open Preferences";
    Serial.println(F("[STORAGE] ✗ Failed to open flash storage"));
    return false;
  }
  
  // Write all location data
  // These writes are atomic and safe - ESP32 handles flash wear leveling
  _prefs.putBool(KEY_VALID, true);
  _prefs.putFloat(KEY_LAT, location.latitude);
  _prefs.putFloat(KEY_LON, location.longitude);
  _prefs.putFloat(KEY_ACC, location.accuracy);
  _prefs.putULong(KEY_TIME, location.timestamp);
  _prefs.putString(KEY_SOURCE, location.source);
  
  // Close Preferences (commits writes to flash)
  _prefs.end();
  
  Serial.println(F("[STORAGE] ✓ Location saved"));
  Serial.print(F("  Source: ")); Serial.println(location.source);
  Serial.print(F("  Lat: ")); Serial.println(location.latitude, 6);
  Serial.print(F("  Lon: ")); Serial.println(location.longitude, 6);
  Serial.print(F("  Accuracy: ")); Serial.print(location.accuracy); Serial.println(F("m"));
  
  return true;
}

LocationFix LocationStorage::loadLocation() {
  if (!_isReady) {
    _lastError = "Storage not initialized";
    Serial.println(F("[STORAGE] ✗ Not initialized"));
    return LocationFix();  // Return invalid location
  }
  
  // Open Preferences in read-only mode
  if (!_prefs.begin(NAMESPACE, true)) {
    _lastError = "Failed to open Preferences";
    Serial.println(F("[STORAGE] ✗ Failed to open flash storage"));
    return LocationFix();
  }
  
  // Check if we have a valid location saved
  bool isValid = _prefs.getBool(KEY_VALID, false);
  
  if (!isValid) {
    _prefs.end();
    Serial.println(F("[STORAGE] No valid location stored"));
    return LocationFix();
  }
  
  // Read all location data
  float lat = _prefs.getFloat(KEY_LAT, 0.0f);
  float lon = _prefs.getFloat(KEY_LON, 0.0f);
  float acc = _prefs.getFloat(KEY_ACC, 9999.0f);
  unsigned long timestamp = _prefs.getULong(KEY_TIME, 0);
  String source = _prefs.getString(KEY_SOURCE, "NONE");
  
  // Close Preferences
  _prefs.end();
  
  // Create LocationFix object
  LocationFix location(lat, lon, acc, source);
  location.timestamp = timestamp;  // Restore original timestamp
  
  Serial.println(F("[STORAGE] ✓ Location loaded from flash"));
  
  return location;
}

bool LocationStorage::hasLocation() {
  if (!_isReady) {
    return false;
  }
  
  // Open Preferences in read-only mode
  if (!_prefs.begin(NAMESPACE, true)) {
    return false;
  }
  
  // Check if valid flag is set
  bool isValid = _prefs.getBool(KEY_VALID, false);
  
  _prefs.end();
  
  return isValid;
}

void LocationStorage::clearLocation() {
  if (!_isReady) {
    Serial.println(F("[STORAGE] ✗ Not initialized"));
    return;
  }
  
  Serial.println(F("[STORAGE] Clearing saved location..."));
  
  // Open Preferences in read-write mode
  if (!_prefs.begin(NAMESPACE, false)) {
    Serial.println(F("[STORAGE] ✗ Failed to open flash storage"));
    return;
  }
  
  // Clear all keys
  _prefs.clear();
  
  _prefs.end();
  
  Serial.println(F("[STORAGE] ✓ Location cleared"));
}

// =======================================================================
// Statistics & Diagnostics
// =======================================================================

void LocationStorage::printStatus() {
  Serial.println(F("\n╔════════════════════════════════════════╗"));
  Serial.println(F("║       STORAGE STATUS REPORT            ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  
  Serial.print(F("Ready: "));
  Serial.println(_isReady ? "YES" : "NO");
  
  Serial.print(F("Has Location: "));
  Serial.println(hasLocation() ? "YES" : "NO");
  
  if (hasLocation()) {
    LocationFix saved = loadLocation();
    Serial.println();
    Serial.print(F("Saved Location:"));
    Serial.println();
    Serial.print(F("  Source: ")); Serial.println(saved.source);
    Serial.print(F("  Coordinates: ")); 
    Serial.print(saved.latitude, 6); Serial.print(F(", "));
    Serial.println(saved.longitude, 6);
    Serial.print(F("  Accuracy: ")); Serial.print(saved.accuracy); Serial.println(F("m"));
    Serial.print(F("  Age: ")); Serial.print(saved.getAgeSeconds()); Serial.println(F("s"));
    Serial.print(F("  Quality: ")); Serial.println(saved.getQualityRating());
  }
  
  Serial.println(F("════════════════════════════════════════\n"));
}