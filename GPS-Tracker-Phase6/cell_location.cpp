// cell_location.cpp - Cell Tower Geolocation Implementation
// =======================================================================
// Implements cell tower triangulation using Google Geolocation API
// Typical accuracy: 500-2000 meters (good for outdoor/rural tracking)
// =======================================================================

#include "cell_location.h"

// =======================================================================
// Constructor
// =======================================================================

CellLocator::CellLocator()
  : _lastError("")
{
}

// =======================================================================
// Geolocation Operations
// =======================================================================

LocationFix CellLocator::getLocation() {
  Serial.println(F("\n[CELL GEO] Starting cell tower geolocation..."));
  
  // Step 1: Get cell tower information from modem
  CellTower tower = getCellTowerInfo();
  
  if (!tower.isValid) {
    _lastError = "No cell tower info available";
    Serial.println(F("[CELL GEO] ✗ Failed to get cell tower info"));
    return LocationFix();  // Return invalid location
  }
  
  Serial.println(F("[CELL GEO] Cell tower info:"));
  Serial.print(F("  MCC: ")); Serial.println(tower.mcc);
  Serial.print(F("  MNC: ")); Serial.println(tower.mnc);
  Serial.print(F("  LAC: ")); Serial.println(tower.lac);
  Serial.print(F("  Cell ID: ")); Serial.println(tower.cellId);
  Serial.print(F("  Signal: ")); Serial.print(tower.signalStrength); Serial.println(F(" dBm"));
  
  // Step 2: Query Google Geolocation API
  LocationFix location = queryGoogleAPI(tower);
  
  if (location.isValid) {
    Serial.println(F("[CELL GEO] ✓ Location acquired"));
    Serial.print(F("  Latitude: ")); Serial.println(location.latitude, 6);
    Serial.print(F("  Longitude: ")); Serial.println(location.longitude, 6);
    Serial.print(F("  Accuracy: ")); Serial.print(location.accuracy); Serial.println(F("m"));
    Serial.print(F("  Quality: ")); Serial.println(location.getQualityRating());
  } else {
    Serial.println(F("[CELL GEO] ✗ Location failed"));
    Serial.print(F("  Error: ")); Serial.println(_lastError);
  }
  
  return location;
}

// =======================================================================
// Private Helper Methods - Cell Tower Info
// =======================================================================

CellLocator::CellTower CellLocator::getCellTowerInfo() {
  Serial.println(F("[CELL GEO] Getting cell tower info from modem..."));
  
  CellTower tower;
  HardwareSerial* modemSerial = &Serial1;
  
  // Get network registration info with cell tower details
  // AT+CEREG=2 enables verbose network registration
  modemSerial->println("AT+CEREG=2");
  delay(500);
  
  // Clear buffer
  while (modemSerial->available()) {
    modemSerial->read();
  }
  
  // Query current registration status
  modemSerial->println("AT+CEREG?");
  delay(1000);
  
  String response = "";
  unsigned long start = millis();
  while (millis() - start < 3000) {
    if (modemSerial->available()) {
      response += modemSerial->readString();
    }
  }
  
  Serial.println(F("[CELL GEO] CEREG response:"));
  Serial.println(response);
  
  // Parse CEREG response
  // Format: +CEREG: 2,1,"LAC","CellID",7
  // Or: +CEREG: 2,1,"2F45","05AFF516",7
  
  int ceregPos = response.indexOf("+CEREG:");
  if (ceregPos < 0) {
    Serial.println(F("[CELL GEO] ✗ No CEREG response"));
    return tower;
  }
  
  // Find the line with CEREG
  int lineEnd = response.indexOf('\n', ceregPos);
  String ceregLine = response.substring(ceregPos, lineEnd);
  
  Serial.print(F("[CELL GEO] Parsing: "));
  Serial.println(ceregLine);
  
  // Parse LAC (TAC) and Cell ID (CI)
  // Your modem returns: +CEREG: 2,1,2F7C,02ABFD01,7  (no quotes, hex fields)
  //
  // Fields:
  //   <n>    = 2
  //   <stat> = 1
  //   <tac>  = 2F7C      -> LAC
  //   <ci>   = 02ABFD01  -> Cell ID
  //   <AcT>  = 7

  // First handle the common no-quote format by splitting on commas
  int firstComma  = ceregLine.indexOf(',');
  int secondComma = ceregLine.indexOf(',', firstComma + 1);
  int thirdComma  = ceregLine.indexOf(',', secondComma + 1);
  int fourthComma = ceregLine.indexOf(',', thirdComma + 1);

  if (firstComma > 0 && secondComma > firstComma && thirdComma > secondComma && fourthComma > thirdComma) {
    // substrings between commas: <tac>, <ci>
    String lacHex    = ceregLine.substring(secondComma + 1, thirdComma);
    String cellIdHex = ceregLine.substring(thirdComma + 1, fourthComma);

    lacHex.trim();
    cellIdHex.trim();

    tower.lac    = (int)strtol(lacHex.c_str(),    NULL, 16);
    tower.cellId = (int)strtol(cellIdHex.c_str(), NULL, 16);

    Serial.print(F("[CELL GEO] LAC (hex): ")); Serial.print(lacHex);
    Serial.print(F(" = ")); Serial.println(tower.lac);
    Serial.print(F("[CELL GEO] Cell ID (hex): ")); Serial.print(cellIdHex);
    Serial.print(F(" = ")); Serial.println(tower.cellId);
  } else {
    Serial.println(F("[CELL GEO] ✗ Could not parse LAC/CellID from CEREG"));
  }

  
  // Get operator info for MCC/MNC
  modemSerial->println("AT+COPS?");
  delay(1000);
  
  response = "";
  start = millis();
  while (millis() - start < 2000) {
    if (modemSerial->available()) {
      response += modemSerial->readString();
    }
  }
  
  Serial.println(F("[CELL GEO] COPS response:"));
  Serial.println(response);
  
  // Parse COPS response
  // Format: +COPS: 0,2,"310260"
  int copsPos = response.indexOf("+COPS:");
  if (copsPos >= 0) {
    int operatorStart = response.indexOf('"', copsPos);
    int operatorEnd = response.indexOf('"', operatorStart + 1);
    
    if (operatorStart > 0 && operatorEnd > operatorStart) {
      String operatorCode = response.substring(operatorStart + 1, operatorEnd);
      
      // First 3 digits = MCC, rest = MNC
      if (operatorCode.length() >= 5) {
        tower.mcc = operatorCode.substring(0, 3).toInt();
        tower.mnc = operatorCode.substring(3).toInt();
        
        Serial.print(F("[CELL GEO] Operator: ")); Serial.println(operatorCode);
        Serial.print(F("[CELL GEO] MCC: ")); Serial.println(tower.mcc);
        Serial.print(F("[CELL GEO] MNC: ")); Serial.println(tower.mnc);
      }
    }
  }
  
  // Get signal strength
  modemSerial->println("AT+CSQ");
  delay(500);
  
  response = "";
  start = millis();
  while (millis() - start < 1000) {
    if (modemSerial->available()) {
      response += modemSerial->readString();
    }
  }
  
  // Parse CSQ response
  // Format: +CSQ: 16,99
  int csqPos = response.indexOf("+CSQ:");
  if (csqPos >= 0) {
    int commaPos = response.indexOf(',', csqPos);
    if (commaPos > csqPos) {
      String rssiStr = response.substring(csqPos + 5, commaPos);
      rssiStr.trim();
      int rssi = rssiStr.toInt();
      
      // Convert RSSI (0-31) to dBm
      // Formula: dBm = -113 + (2 * RSSI)
      if (rssi >= 0 && rssi <= 31) {
        tower.signalStrength = -113 + (2 * rssi);
      }
    }
  }
  
  // Validate we have minimum required data
  if (tower.mcc > 0 && tower.mnc >= 0 && tower.lac > 0 && tower.cellId > 0) {
    tower.isValid = true;
    Serial.println(F("[CELL GEO] ✓ Cell tower info complete"));
  } else {
    Serial.println(F("[CELL GEO] ✗ Incomplete cell tower info"));
  }
  
  return tower;
}

// =======================================================================
// Private Helper Methods - Google API
// =======================================================================

LocationFix CellLocator::queryGoogleAPI(const CellTower& tower) {
  Serial.println(F("[CELL GEO] Querying Google Geolocation API..."));
  
  // Build JSON payload
  String jsonPayload = buildJsonPayload(tower);
  
  Serial.println(F("[CELL GEO] JSON payload:"));
  Serial.println(jsonPayload);
  
  // Google Geolocation API endpoint
  String url = "https://www.googleapis.com/geolocation/v1/geolocate?key=";
  url += GOOGLE_API_KEY;
  
  Serial.println(F("[CELL GEO] Sending request via cellular data..."));
  
  String response = sendHttpPostViaModem(url, jsonPayload);
  
  if (response.length() == 0) {
    _lastError = "Modem HTTP request failed";
    Serial.println(F("[CELL GEO] ✗ Modem HTTP failed"));
    return LocationFix();
  }
  
  Serial.println(F("[CELL GEO] Response received:"));
  Serial.println(response);
  
  // Parse response
  return parseGoogleResponse(response);
}

String CellLocator::buildJsonPayload(const CellTower& tower) {
  // Use ArduinoJson to build payload
  StaticJsonDocument<512> doc;
  
  // Add cell towers array
  JsonArray cellTowers = doc.createNestedArray("cellTowers");
  JsonObject cell = cellTowers.createNestedObject();
  
  // Add cell tower data
  cell["mobileCountryCode"] = tower.mcc;
  cell["mobileNetworkCode"] = tower.mnc;
  cell["locationAreaCode"] = tower.lac;
  cell["cellId"] = tower.cellId;
  
  if (tower.signalStrength != 0) {
    cell["signalStrength"] = tower.signalStrength;
  }
  
  // Serialize to string
  String output;
  serializeJson(doc, output);
  
  return output;
}

LocationFix CellLocator::parseGoogleResponse(const String& json) {
  // Parse JSON response from Google
  StaticJsonDocument<1024> doc;
  
  DeserializationError error = deserializeJson(doc, json);
  
  if (error) {
    _lastError = "JSON parse error: " + String(error.c_str());
    Serial.print(F("[CELL GEO] ✗ JSON parse failed: "));
    Serial.println(error.c_str());
    return LocationFix();
  }
  
  // Extract location
  if (!doc.containsKey("location")) {
    _lastError = "No location in response";
    Serial.println(F("[CELL GEO] ✗ Response missing 'location' field"));
    return LocationFix();
  }
  
  float lat = doc["location"]["lat"];
  float lon = doc["location"]["lng"];
  float accuracy = doc["accuracy"] | 1000.0f;  // Default to 1000m if not present
  
  // Validate coordinates
  if (lat < -90 || lat > 90 || lon < -180 || lon > 180) {
    _lastError = "Invalid coordinates";
    Serial.println(F("[CELL GEO] ✗ Invalid coordinates in response"));
    return LocationFix();
  }
  
  // Create and return LocationFix
  LocationFix location(lat, lon, accuracy, "CELL");
  
  return location;
}

// Send HTTP POST request via modem AT commands
String CellLocator::sendHttpPostViaModem(const String& url, const String& jsonPayload) {
  Serial.println(F("[CELL GEO] Using modem HTTP client..."));
  
  HardwareSerial* modemSerial = &Serial1;
  
  // Step 1: Initialize HTTP service
  modemSerial->println("AT+HTTPTERM");
  delay(500);
  
  modemSerial->println("AT+HTTPINIT");
  delay(1000);
  
  String response = "";
  unsigned long start = millis();
  while (millis() - start < 2000) {
    if (modemSerial->available()) {
      response += modemSerial->readString();
    }
  }
  
  if (response.indexOf("OK") < 0) {
    Serial.println(F("[CELL GEO] ✗ HTTP init failed"));
    return "";
  }
  
  Serial.println(F("[CELL GEO] ✓ HTTP initialized"));
  
  // Step 2: Set parameters
  modemSerial->println("AT+HTTPPARA=\"CID\",1");
  delay(500);
  
  modemSerial->print("AT+HTTPPARA=\"URL\",\"");
  modemSerial->print(url);
  modemSerial->println("\"");
  delay(500);
  
  modemSerial->println("AT+HTTPPARA=\"CONTENT\",\"application/json\"");
  delay(500);
  
  Serial.println(F("[CELL GEO] ✓ Parameters set"));
  
  // Step 3: Set HTTP body
  int dataLen = jsonPayload.length();
  modemSerial->print("AT+HTTPDATA=");
  modemSerial->print(dataLen);
  modemSerial->println(",10000");
  delay(500);
  
  // Wait for DOWNLOAD prompt
  start = millis();
  bool gotPrompt = false;
  while (millis() - start < 2000) {
    if (modemSerial->available()) {
      String resp = modemSerial->readString();
      if (resp.indexOf("DOWNLOAD") >= 0) {
        gotPrompt = true;
        break;
      }
    }
  }
  
  if (!gotPrompt) {
    Serial.println(F("[CELL GEO] ✗ No DOWNLOAD prompt"));
    modemSerial->println("AT+HTTPTERM");
    return "";
  }
  
  modemSerial->print(jsonPayload);
  delay(1000);
  
  Serial.println(F("[CELL GEO] ✓ Data uploaded"));
  
  // Step 4: Execute HTTP POST
  modemSerial->println("AT+HTTPACTION=1");
  delay(5000);
  
  response = "";
  start = millis();
  while (millis() - start < 10000) {
    while (modemSerial->available()) {
      response += modemSerial->readString();
    }
    if (response.indexOf("+HTTPACTION:") >= 0) {
      break;
    }
  }
  
  Serial.println(F("[CELL GEO] HTTP action response:"));
  Serial.println(response);
  
  // Parse HTTPACTION line
  int actionIndex = response.indexOf("+HTTPACTION:");
  if (actionIndex < 0) {
    Serial.println(F("[CELL GEO] ✗ No HTTPACTION line"));
    modemSerial->println("AT+HTTPTERM");
    return "";
  }
  
  int firstComma = response.indexOf(',', actionIndex);
  int secondComma = response.indexOf(',', firstComma + 1);
  
  if (firstComma < 0 || secondComma < 0) {
    Serial.println(F("[CELL GEO] ✗ Could not parse HTTPACTION"));
    modemSerial->println("AT+HTTPTERM");
    return "";
  }
  
  String statusStr = response.substring(firstComma + 1, secondComma);
  String lenStr = response.substring(secondComma + 1);
  statusStr.trim();
  lenStr.trim();
  
  int statusCode = statusStr.toInt();
  int bodyLen = lenStr.toInt();
  
  if (statusCode != 200 || bodyLen <= 0) {
    Serial.print(F("[CELL GEO] ✗ HTTP status not OK: "));
    Serial.println(statusCode);
    modemSerial->println("AT+HTTPTERM");
    return "";
  }
  
  Serial.print(F("[CELL GEO] ✓ Got HTTP "));
  Serial.print(statusCode);
  Serial.print(F(", length="));
  Serial.println(bodyLen);
  
  // Step 5: Read HTTP response body
  while (modemSerial->available()) modemSerial->read();
  
  modemSerial->print("AT+HTTPREAD=0,");
  modemSerial->println(bodyLen);
  delay(2000);
  
  response = "";
  start = millis();
  while (millis() - start < 5000) {
    if (modemSerial->available()) {
      response += modemSerial->readString();
    }
  }
  
  Serial.println(F("[CELL GEO] Raw HTTP response:"));
  Serial.println(response);
  
  // Step 6: Terminate HTTP
  modemSerial->println("AT+HTTPTERM");
  delay(500);
  
  // Extract JSON from response
  int jsonStart = response.indexOf('{');
  int jsonEnd = response.lastIndexOf('}');
  
  if (jsonStart < 0 || jsonEnd < 0 || jsonEnd <= jsonStart) {
    Serial.println(F("[CELL GEO] ✗ No JSON in response"));
    return "";
  }
  
  String jsonResponse = response.substring(jsonStart, jsonEnd + 1);
  jsonResponse.trim();
  
  return jsonResponse;
}