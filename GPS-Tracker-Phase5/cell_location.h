// cell_location.h - Cell Tower Geolocation
// =======================================================================
// Uses cell tower triangulation and Google Geolocation API to determine
// device location with 500-2000m accuracy. Works anywhere with signal.
// =======================================================================

#ifndef CELL_LOCATION_H
#define CELL_LOCATION_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include "config.h"
#include "location.h"

// =======================================================================
// CellLocator Class
// =======================================================================
// Performs cell tower-based geolocation using Google Geolocation API
// =======================================================================

class CellLocator {
public:
  // Constructor
  CellLocator();
  
  // =======================================================================
  // Geolocation Operations
  // =======================================================================
  
  // Get location using cell tower information
  // Returns: LocationFix with cell-based coordinates
  // Accuracy: Typically 500-2000 meters
  LocationFix getLocation();
  
  // Check if cell locator is ready
  bool isReady() const { return true; }  // Always ready (uses modem)
  
  // Get last error message
  String getLastError() const { return _lastError; }

private:
  // =======================================================================
  // Private Members
  // =======================================================================
  
  String _lastError;        // Last error message
  
  // =======================================================================
  // Cell Tower Information Structure
  // =======================================================================
  
  struct CellTower {
    int mcc;              // Mobile Country Code
    int mnc;              // Mobile Network Code
    int lac;              // Location Area Code
    int cellId;           // Cell ID
    int signalStrength;   // Signal strength (dBm)
    bool isValid;
    
    CellTower() : mcc(0), mnc(0), lac(0), cellId(0), signalStrength(0), isValid(false) {}
  };
  
  // =======================================================================
  // Private Helper Methods - Cell Tower Info
  // =======================================================================
  
  // Get cell tower information from modem
  CellTower getCellTowerInfo();
  
  // =======================================================================
  // Private Helper Methods - Google API
  // =======================================================================
  
  // Query Google Geolocation API with cell tower data
  // Returns: LocationFix with coordinates
  LocationFix queryGoogleAPI(const CellTower& tower);
  
  // Build JSON payload for Google API
  String buildJsonPayload(const CellTower& tower);
  
  // Parse Google API JSON response
  LocationFix parseGoogleResponse(const String& json);
  
  // Send HTTP POST via modem AT commands (uses cellular data)
  String sendHttpPostViaModem(const String& url, const String& jsonPayload);
};

#endif // CELL_LOCATION_H