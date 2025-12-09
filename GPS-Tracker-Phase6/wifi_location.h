// wifi_location.h - WiFi-Based Geolocation
// =======================================================================
// Uses WiFi network scanning and Google Geolocation API to determine
// device location with 20-50m accuracy. Works indoors where GPS fails.
// =======================================================================

#ifndef WIFI_LOCATION_H
#define WIFI_LOCATION_H

#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "config.h"
#include "location.h"

// =======================================================================
// WiFiLocator Class
// =======================================================================
// Performs WiFi-based geolocation using Google Geolocation API
// =======================================================================

class WiFiLocator {
public:
  // Constructor
  WiFiLocator();
  
  // =======================================================================
  // Geolocation Operations
  // =======================================================================
  
  // Get location using WiFi networks
  // Returns: LocationFix with WiFi-based coordinates
  // Accuracy: Typically 20-50 meters
  LocationFix getLocation();
  
  // Check if WiFi locator is ready
  bool isReady() const { return true; }  // Always ready (uses WiFi hardware)
  
  // Get last error message
  String getLastError() const { return _lastError; }

private:
  // =======================================================================
  // Private Members
  // =======================================================================
  
  String _lastError;        // Last error message
  
  // =======================================================================
  // Private Helper Methods - WiFi Scanning
  // =======================================================================
  
  // Scan for WiFi networks
  // Returns: Number of networks found
  int scanNetworks();
  
  // =======================================================================
  // Private Helper Methods - Google API
  // =======================================================================
  
  // Query Google Geolocation API with WiFi data
  // Returns: LocationFix with coordinates
  LocationFix queryGoogleAPI(int numNetworks);
  
  // Build JSON payload for Google API
  String buildJsonPayload(int numNetworks);
  
  // Parse Google API JSON response
  LocationFix parseGoogleResponse(const String& json);
  
  // Send HTTP POST via modem AT commands (uses cellular data)
  String sendHttpPostViaModem(const String& url, const String& jsonPayload);
};

#endif // WIFI_LOCATION_H