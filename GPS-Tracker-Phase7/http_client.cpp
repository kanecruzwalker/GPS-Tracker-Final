// =======================================================================
// HTTP CLIENT IMPLEMENTATION - FIXED VERSION 2
// =======================================================================
// Fixed: Better HTTPACTION response parsing - waits for full response
// =======================================================================

#include "http_client.h"
#include "config.h"

// Use Serial1 for modem (matching your modem.cpp)
#define ModemSerial Serial1

// Debug flag - set to true for verbose output
#define HTTP_DEBUG true

// =======================================================================
// CONSTRUCTOR
// =======================================================================
CloudClient::CloudClient() : initialized(false) {
}

// =======================================================================
// INITIALIZE HTTP CLIENT
// =======================================================================
bool CloudClient::begin() {
  debugPrint("[HTTP] Initializing cloud client...");
  
  // Test basic modem communication
  String response = sendATCommand("AT", "OK", 1000);
  debugPrint("[HTTP] AT response: " + response);
  
  // Activate PDP context (required for data!)
  debugPrint("[HTTP] Activating PDP context...");
  
  // First, check if already activated
  response = sendATCommand("AT+CGACT?", "OK", 3000);
  debugPrint("[HTTP] CGACT status: " + response);
  
  // Activate PDP context 1
  response = sendATCommand("AT+CGACT=1,1", "OK", 10000);
  debugPrint("[HTTP] CGACT activate: " + response);
  
  // Verify we have an IP
  response = sendATCommand("AT+CGPADDR=1", "OK", 3000);
  debugPrint("[HTTP] IP Address: " + response);
  
  // Configure HTTP to use SSL (Firebase requires HTTPS)
  debugPrint("[HTTP] Configuring SSL...");
  sendATCommand("AT+HTTPSSL=1", "OK", 2000);
  
  initialized = true;
  debugPrint("[HTTP] Cloud client ready");
  return true;
}

// =======================================================================
// GET LATEST COMMAND FROM CLOUD
// =======================================================================
String CloudClient::getLatestCommand() {
  debugPrint("[HTTP] Polling for commands...");
  
  if (!initialized) {
    debugPrint("[HTTP] ERROR: Not initialized");
    return "";
  }
  
  // Build full URL
  String url = "https://";
  url += CLOUD_BASE_URL;
  url += CLOUD_GET_COMMAND_PATH;
  
  // Make GET request
  String response;
  if (!httpGET(url, response)) {
    debugPrint("[HTTP] Failed to get command");
    return "";
  }
  
  // Parse JSON response
  String command = extractJSONValue(response, "command");
  
  if (command == "null" || command.length() == 0) {
    debugPrint("[HTTP] No pending commands");
    return "";
  }
  
  debugPrint("[HTTP] Received command: " + command);
  return command;
}

// =======================================================================
// POST LOCATION TO CLOUD
// =======================================================================
bool CloudClient::postLocation(const CloudLocation& location) {
  debugPrint("[HTTP] Posting location...");
  
  if (!initialized || !location.isValid) {
    debugPrint("[HTTP] ERROR: Invalid location or not initialized");
    return false;
  }
  
  // Build JSON payload
  String jsonData = "{";
  jsonData += "\"latitude\":" + String(location.latitude, 6) + ",";
  jsonData += "\"longitude\":" + String(location.longitude, 6) + ",";
  jsonData += "\"accuracy\":" + String(location.accuracy, 2) + ",";
  jsonData += "\"source\":\"" + location.source + "\"";
  jsonData += "}";
  
  debugPrint("[HTTP] JSON: " + jsonData);
  
  // Build full URL
  String url = "https://";
  url += CLOUD_BASE_URL;
  url += CLOUD_POST_LOCATION_PATH;
  
  // Make POST request
  String response;
  if (!httpPOST(url, jsonData, response)) {
    debugPrint("[HTTP] Failed to post location");
    return false;
  }
  
  debugPrint("[HTTP] Location posted successfully");
  return true;
}

// =======================================================================
// POST STATUS TO CLOUD
// =======================================================================
bool CloudClient::postStatus(const CloudStatus& status) {
  debugPrint("[HTTP] Posting status...");
  
  if (!initialized || !status.isValid) {
    debugPrint("[HTTP] ERROR: Invalid status or not initialized");
    return false;
  }
  
  // Build JSON payload
  String jsonData = "{";
  jsonData += "\"battery\":" + String(status.battery) + ",";
  jsonData += "\"signal\":" + String(status.signal) + ",";
  jsonData += "\"bleActive\":" + String(status.bleActive ? "true" : "false");
  jsonData += "}";
  
  debugPrint("[HTTP] JSON: " + jsonData);
  
  // Build full URL
  String url = "https://";
  url += CLOUD_BASE_URL;
  url += CLOUD_POST_STATUS_PATH;
  
  // Make POST request
  String response;
  if (!httpPOST(url, jsonData, response)) {
    debugPrint("[HTTP] Failed to post status");
    return false;
  }
  
  debugPrint("[HTTP] Status posted successfully");
  return true;
}

// =======================================================================
// TEST CONNECTION
// =======================================================================
bool CloudClient::testConnection() {
  debugPrint("[HTTP] Testing connection...");
  
  String url = "https://";
  url += CLOUD_BASE_URL;
  url += "/health";
  
  String response;
  bool success = httpGET(url, response);
  
  if (success) {
    debugPrint("[HTTP] Connection test: SUCCESS");
    debugPrint("[HTTP] Response: " + response);
  } else {
    debugPrint("[HTTP] Connection test: FAILED");
  }
  
  return success;
}

// =======================================================================
// WAIT FOR HTTPACTION RESPONSE - NEW HELPER FUNCTION
// =======================================================================
// Returns: status code (200 = success), or -1 on error
// Also returns data length via reference parameter
// =======================================================================
int CloudClient::waitForHttpAction(int& dataLength, unsigned long timeout) {
  dataLength = 0;
  String buffer = "";
  unsigned long startTime = millis();
  
  debugPrint("[HTTP] Waiting for HTTPACTION response...");
  
  while (millis() - startTime < timeout) {
    while (ModemSerial.available()) {
      char c = ModemSerial.read();
      buffer += c;
      Serial.print(c);  // Echo to serial
    }
    
    // Look for complete HTTPACTION response
    // Format: +HTTPACTION: <method>,<status>,<datalen>
    // Example: +HTTPACTION: 0,200,67
    int actionIdx = buffer.indexOf("+HTTPACTION:");
    if (actionIdx >= 0) {
      // Find the data after the colon
      int colonIdx = buffer.indexOf(':', actionIdx);
      if (colonIdx >= 0) {
        // Look for end of line or enough characters
        int lineEnd = buffer.indexOf('\n', colonIdx);
        if (lineEnd < 0) lineEnd = buffer.indexOf('\r', colonIdx);
        
        // Need at least a few chars after colon for the data
        String afterColon = "";
        if (lineEnd > colonIdx) {
          afterColon = buffer.substring(colonIdx + 1, lineEnd);
        } else if (buffer.length() > colonIdx + 10) {
          afterColon = buffer.substring(colonIdx + 1);
        }
        
        afterColon.trim();
        debugPrint("\n[HTTP] After colon: '" + afterColon + "'");
        
        // Parse: <method>,<status>,<datalen>
        // Find the commas
        int comma1 = afterColon.indexOf(',');
        int comma2 = afterColon.indexOf(',', comma1 + 1);
        
        if (comma1 > 0 && comma2 > comma1) {
          String statusStr = afterColon.substring(comma1 + 1, comma2);
          String lenStr = afterColon.substring(comma2 + 1);
          
          // Clean up the strings
          statusStr.trim();
          lenStr.trim();
          
          // Remove any trailing garbage
          int spaceIdx = lenStr.indexOf(' ');
          if (spaceIdx > 0) lenStr = lenStr.substring(0, spaceIdx);
          int crIdx = lenStr.indexOf('\r');
          if (crIdx > 0) lenStr = lenStr.substring(0, crIdx);
          int nlIdx = lenStr.indexOf('\n');
          if (nlIdx > 0) lenStr = lenStr.substring(0, nlIdx);
          
          debugPrint("[HTTP] Parsed status: '" + statusStr + "', length: '" + lenStr + "'");
          
          int statusCode = statusStr.toInt();
          dataLength = lenStr.toInt();
          
          if (statusCode > 0) {
            debugPrint("[HTTP] Status code: " + String(statusCode) + ", Data length: " + String(dataLength));
            return statusCode;
          }
        }
      }
    }
    
    delay(10);  // Small delay to avoid busy-waiting
  }
  
  debugPrint("\n[HTTP] HTTPACTION timeout. Buffer: " + buffer);
  return -1;
}

// =======================================================================
// HTTP GET REQUEST - FIXED VERSION
// =======================================================================
bool CloudClient::httpGET(const String& url, String& response) {
  debugPrint("[HTTP] === Starting GET request ===");
  debugPrint("[HTTP] URL: " + url);
  
  // Step 1: Terminate any existing HTTP session
  debugPrint("[HTTP] Terminating any existing session...");
  sendATCommand("AT+HTTPTERM", "OK", 2000);
  delay(500);
  
  // Step 2: Initialize HTTP
  debugPrint("[HTTP] Initializing HTTP...");
  String initResp = sendATCommand("AT+HTTPINIT", "OK", 3000);
  debugPrint("[HTTP] HTTPINIT response: " + initResp);
  
  if (initResp.indexOf("OK") < 0 && initResp.indexOf("ERROR") >= 0) {
    debugPrint("[HTTP] HTTPINIT failed, retrying...");
    sendATCommand("AT+HTTPTERM", "OK", 2000);
    delay(1000);
    initResp = sendATCommand("AT+HTTPINIT", "OK", 3000);
    if (initResp.indexOf("OK") < 0) {
      debugPrint("[HTTP] HTTPINIT retry failed");
      return false;
    }
  }
  
  // Step 3: Set CID (PDP context)
  debugPrint("[HTTP] Setting CID...");
  sendATCommand("AT+HTTPPARA=\"CID\",1", "OK", 2000);
  
  // Step 4: Enable SSL for HTTPS
  debugPrint("[HTTP] Enabling SSL...");
  sendATCommand("AT+HTTPSSL=1", "OK", 2000);
  
  // Step 5: Set URL
  debugPrint("[HTTP] Setting URL...");
  String urlCmd = "AT+HTTPPARA=\"URL\",\"" + url + "\"";
  String urlResp = sendATCommand(urlCmd, "OK", 3000);
  debugPrint("[HTTP] URL set response: " + urlResp);
  
  // Step 6: Clear buffer and execute GET request
  while (ModemSerial.available()) ModemSerial.read();
  
  debugPrint("[HTTP] Executing GET request (HTTPACTION=0)...");
  ModemSerial.println("AT+HTTPACTION=0");
  
  // Step 7: Wait for HTTPACTION response
  int dataLength = 0;
  int statusCode = waitForHttpAction(dataLength, 30000);
  
  if (statusCode < 0) {
    debugPrint("[HTTP] ERROR: No valid HTTPACTION response");
    sendATCommand("AT+HTTPTERM", "OK", 2000);
    return false;
  }
  
  if (statusCode != 200) {
    debugPrint("[HTTP] ERROR: HTTP status " + String(statusCode));
    sendATCommand("AT+HTTPTERM", "OK", 2000);
    return false;
  }
  
  if (dataLength <= 0) {
    debugPrint("[HTTP] ERROR: No data returned");
    sendATCommand("AT+HTTPTERM", "OK", 2000);
    return false;
  }
  
  // Step 8: Read response body
  debugPrint("[HTTP] Reading " + String(dataLength) + " bytes...");
  delay(500);
  
  // Clear buffer
  while (ModemSerial.available()) ModemSerial.read();
  
  // Request the data
  ModemSerial.print("AT+HTTPREAD=0,");
  ModemSerial.println(dataLength);
  delay(2000);
  
  String readResp = "";
  unsigned long startTime = millis();
  while (millis() - startTime < 5000) {
    if (ModemSerial.available()) {
      readResp += (char)ModemSerial.read();
    }
  }
  
  debugPrint("[HTTP] HTTPREAD response: " + readResp);
  
  // Step 9: Terminate HTTP session
  sendATCommand("AT+HTTPTERM", "OK", 2000);
  
  // Step 10: Extract JSON from response
  int jsonStart = readResp.indexOf('{');
  int jsonEnd = readResp.lastIndexOf('}');
  
  if (jsonStart >= 0 && jsonEnd > jsonStart) {
    response = readResp.substring(jsonStart, jsonEnd + 1);
    debugPrint("[HTTP] Extracted JSON: " + response);
    return true;
  }
  
  debugPrint("[HTTP] ERROR: No JSON found in response");
  return false;
}

// =======================================================================
// HTTP POST REQUEST - FIXED VERSION
// =======================================================================
bool CloudClient::httpPOST(const String& url, const String& jsonData, String& response) {
  debugPrint("[HTTP] === Starting POST request ===");
  debugPrint("[HTTP] URL: " + url);
  debugPrint("[HTTP] Data: " + jsonData);
  
  // Step 1: Terminate any existing session
  sendATCommand("AT+HTTPTERM", "OK", 2000);
  delay(500);
  
  // Step 2: Initialize HTTP
  debugPrint("[HTTP] Initializing HTTP...");
  String initResp = sendATCommand("AT+HTTPINIT", "OK", 3000);
  if (initResp.indexOf("OK") < 0) {
    sendATCommand("AT+HTTPTERM", "OK", 2000);
    delay(500);
    initResp = sendATCommand("AT+HTTPINIT", "OK", 3000);
    if (initResp.indexOf("OK") < 0) {
      debugPrint("[HTTP] HTTPINIT failed");
      return false;
    }
  }
  
  // Step 3: Set CID
  sendATCommand("AT+HTTPPARA=\"CID\",1", "OK", 2000);
  
  // Step 4: Enable SSL
  sendATCommand("AT+HTTPSSL=1", "OK", 2000);
  
  // Step 5: Set URL
  String urlCmd = "AT+HTTPPARA=\"URL\",\"" + url + "\"";
  sendATCommand(urlCmd, "OK", 3000);
  
  // Step 6: Set content type
  sendATCommand("AT+HTTPPARA=\"CONTENT\",\"application/json\"", "OK", 2000);
  
  // Step 7: Set data to send
  int dataLen = jsonData.length();
  debugPrint("[HTTP] Setting data length: " + String(dataLen));
  
  String dataCmd = "AT+HTTPDATA=" + String(dataLen) + ",10000";
  ModemSerial.println(dataCmd);
  
  // Wait for DOWNLOAD prompt
  String downloadResp = "";
  unsigned long startTime = millis();
  while (millis() - startTime < 3000) {
    if (ModemSerial.available()) {
      downloadResp += ModemSerial.readString();
      if (downloadResp.indexOf("DOWNLOAD") >= 0) {
        break;
      }
    }
  }
  
  debugPrint("[HTTP] HTTPDATA response: " + downloadResp);
  
  if (downloadResp.indexOf("DOWNLOAD") < 0) {
    debugPrint("[HTTP] ERROR: No DOWNLOAD prompt");
    sendATCommand("AT+HTTPTERM", "OK", 2000);
    return false;
  }
  
  // Step 8: Send JSON data
  debugPrint("[HTTP] Sending JSON data...");
  ModemSerial.print(jsonData);
  delay(1000);
  
  // Step 9: Clear buffer and execute POST
  while (ModemSerial.available()) ModemSerial.read();
  
  debugPrint("[HTTP] Executing POST (HTTPACTION=1)...");
  ModemSerial.println("AT+HTTPACTION=1");
  
  // Step 10: Wait for HTTPACTION response
  int responseLength = 0;
  int statusCode = waitForHttpAction(responseLength, 30000);
  
  if (statusCode < 0) {
    debugPrint("[HTTP] ERROR: No valid HTTPACTION response");
    sendATCommand("AT+HTTPTERM", "OK", 2000);
    return false;
  }
  
  if (statusCode != 200) {
    debugPrint("[HTTP] ERROR: HTTP status " + String(statusCode));
    sendATCommand("AT+HTTPTERM", "OK", 2000);
    return false;
  }
  
  // Step 11: Read response if available
  if (responseLength > 0) {
    delay(500);
    while (ModemSerial.available()) ModemSerial.read();
    
    ModemSerial.print("AT+HTTPREAD=0,");
    ModemSerial.println(responseLength);
    delay(2000);
    
    String readResp = "";
    startTime = millis();
    while (millis() - startTime < 5000) {
      if (ModemSerial.available()) {
        readResp += (char)ModemSerial.read();
      }
    }
    
    // Extract JSON
    int jsonStart = readResp.indexOf('{');
    int jsonEnd = readResp.lastIndexOf('}');
    
    if (jsonStart >= 0 && jsonEnd > jsonStart) {
      response = readResp.substring(jsonStart, jsonEnd + 1);
      debugPrint("[HTTP] Response: " + response);
    }
  }
  
  // Terminate
  sendATCommand("AT+HTTPTERM", "OK", 2000);
  
  debugPrint("[HTTP] POST completed successfully");
  return true;
}

// =======================================================================
// HTTP INIT (kept for compatibility)
// =======================================================================
bool CloudClient::httpInit() {
  String response = sendATCommand("AT+HTTPINIT", "OK", 3000);
  return (response.indexOf("OK") >= 0);
}

// =======================================================================
// HTTP TERMINATE
// =======================================================================
bool CloudClient::httpTerminate() {
  String response = sendATCommand("AT+HTTPTERM", "OK", 2000);
  return (response.indexOf("OK") >= 0);
}

// =======================================================================
// SEND AT COMMAND
// =======================================================================
String CloudClient::sendATCommand(const String& command, const String& expectedResponse, unsigned long timeout) {
  // Clear input buffer
  while (ModemSerial.available()) {
    ModemSerial.read();
  }
  
  ModemSerial.println(command);
  
  String response = "";
  unsigned long startTime = millis();
  
  while (millis() - startTime < timeout) {
    if (ModemSerial.available()) {
      char c = ModemSerial.read();
      response += c;
      
      if (response.indexOf(expectedResponse) >= 0) {
        break;
      }
      if (response.indexOf("ERROR") >= 0) {
        break;
      }
    }
  }
  
  return response;
}

// =======================================================================
// EXTRACT JSON VALUE
// =======================================================================
String CloudClient::extractJSONValue(const String& json, const String& key) {
  String searchKey = "\"" + key + "\":";
  int keyIndex = json.indexOf(searchKey);
  
  if (keyIndex < 0) {
    return "";
  }
  
  int valueStart = keyIndex + searchKey.length();
  
  // Skip whitespace
  while (valueStart < (int)json.length() && json.charAt(valueStart) == ' ') {
    valueStart++;
  }
  
  // Check if value is a string
  if (json.charAt(valueStart) == '"') {
    valueStart++;
    int valueEnd = json.indexOf('"', valueStart);
    if (valueEnd > valueStart) {
      return json.substring(valueStart, valueEnd);
    }
  }
  // Check if null
  else if (json.substring(valueStart, valueStart + 4) == "null") {
    return "null";
  }
  // Number or boolean
  else {
    int valueEnd = valueStart;
    while (valueEnd < (int)json.length() && 
           json.charAt(valueEnd) != ',' && 
           json.charAt(valueEnd) != '}' &&
           json.charAt(valueEnd) != ' ') {
      valueEnd++;
    }
    return json.substring(valueStart, valueEnd);
  }
  
  return "";
}

// =======================================================================
// DEBUG PRINT
// =======================================================================
void CloudClient::debugPrint(const String& message) {
  if (HTTP_DEBUG) {
    Serial.println(message);
  }
}