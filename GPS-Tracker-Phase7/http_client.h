// =======================================================================
// HTTP CLIENT FOR GPS TRACKER - FIXED VERSION 2
// =======================================================================
// Handles communication with Firebase Cloud Functions
// Uses SIM7670G modem HTTP AT commands
// =======================================================================

#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include <Arduino.h>
#include "config.h"

// =======================================================================
// LOCATION DATA STRUCTURE
// =======================================================================
struct CloudLocation {
  float latitude;
  float longitude;
  float accuracy;
  String source;  // "WIFI" or "CELL"
  bool isValid;
  
  CloudLocation() : latitude(0), longitude(0), accuracy(0), source(""), isValid(false) {}
};

// =======================================================================
// STATUS DATA STRUCTURE
// =======================================================================
struct CloudStatus {
  int battery;
  int signal;
  bool bleActive;
  bool isValid;
  
  CloudStatus() : battery(0), signal(0), bleActive(false), isValid(false) {}
};

// =======================================================================
// HTTP CLIENT CLASS
// =======================================================================
class CloudClient {
public:
  CloudClient();
  
  // Initialize HTTP client (call once in setup)
  bool begin();
  
  // Poll for latest command from cloud
  // Returns: "WIFI", "CELL", "BLE_START", "BLE_STOP", "STATUS", or ""
  String getLatestCommand();
  
  // Post location data to cloud
  bool postLocation(const CloudLocation& location);
  
  // Post status data to cloud
  bool postStatus(const CloudStatus& status);
  
  // Test if HTTP is working
  bool testConnection();

private:
  bool initialized;
  
  // HTTP request helpers
  bool httpInit();
  bool httpTerminate();
  bool httpGET(const String& url, String& response);
  bool httpPOST(const String& url, const String& jsonData, String& response);
  
  // Wait for HTTPACTION response and parse it
  // Returns: HTTP status code (200 = success), -1 on error
  // dataLength: returns the response data length
  int waitForHttpAction(int& dataLength, unsigned long timeout);
  
  // AT command helper
  String sendATCommand(const String& command, const String& expectedResponse, unsigned long timeout);
  
  // JSON parsing helpers
  String extractJSONValue(const String& json, const String& key);
  
  // Debug helpers
  void debugPrint(const String& message);
};

#endif // HTTP_CLIENT_H