// wifi_location.cpp - WiFi-Based Geolocation Implementation
// =======================================================================
// Implements WiFi scanning and Google Geolocation API integration
// Typical accuracy: 20-50 meters (excellent for indoor tracking)
// =======================================================================

#include "wifi_location.h"

// =======================================================================
// Constructor
// =======================================================================

WiFiLocator::WiFiLocator()
  : _lastError("") {
}

// =======================================================================
// Geolocation Operations
// =======================================================================

LocationFix WiFiLocator::getLocation() {
  Serial.println(F("\n[WIFI GEO] Starting WiFi geolocation..."));

  // Step 1: Scan for WiFi networks
  int numNetworks = scanNetworks();

  if (numNetworks == 0) {
    _lastError = "No WiFi networks found";
    Serial.println(F("[WIFI GEO] ✗ No WiFi networks detected"));
    Serial.println(F("[WIFI GEO] Try moving closer to WiFi routers"));
    return LocationFix();  // Return invalid location
  }

  Serial.print(F("[WIFI GEO] Found "));
  Serial.print(numNetworks);
  Serial.println(F(" WiFi networks"));

  // Step 2: Query Google Geolocation API
  LocationFix location = queryGoogleAPI(numNetworks);

  // Step 3: Clean up - disconnect WiFi
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(WIFI_STABILIZE_DELAY_MS);

  if (location.isValid) {
    Serial.println(F("[WIFI GEO] ✓ Location acquired"));
    Serial.print(F("  Latitude: "));
    Serial.println(location.latitude, 6);
    Serial.print(F("  Longitude: "));
    Serial.println(location.longitude, 6);
    Serial.print(F("  Accuracy: "));
    Serial.print(location.accuracy);
    Serial.println(F("m"));
    Serial.print(F("  Quality: "));
    Serial.println(location.getQualityRating());
  } else {
    Serial.println(F("[WIFI GEO] ✗ Location failed"));
    Serial.print(F("  Error: "));
    Serial.println(_lastError);
  }

  return location;
}

// =======================================================================
// Private Helper Methods - WiFi Scanning
// =======================================================================

int WiFiLocator::scanNetworks() {
  Serial.println(F("[WIFI GEO] Scanning for WiFi networks..."));

  // Set WiFi to station mode
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  // Perform scan
  int n = WiFi.scanNetworks();

  if (n == 0) {
    return 0;
  }

  // Print scan results for debugging
  Serial.println(F("[WIFI GEO] WiFi scan results:"));
  for (int i = 0; i < n && i < 10; i++) {  // Show first 10
    Serial.print(F("  "));
    Serial.print(i + 1);
    Serial.print(F(": "));
    Serial.print(WiFi.SSID(i));
    Serial.print(F(" ("));
    Serial.print(WiFi.RSSI(i));
    Serial.println(F(" dBm)"));
  }

  return n;
}

// =======================================================================
// Private Helper Methods - Google API
// =======================================================================

LocationFix WiFiLocator::queryGoogleAPI(int numNetworks) {
  Serial.println(F("[WIFI GEO] Querying Google Geolocation API..."));

  // Build JSON payload
  String jsonPayload = buildJsonPayload(numNetworks);

  Serial.println(F("[WIFI GEO] JSON payload:"));
  Serial.println(jsonPayload);

  // Use TinyGSM's HTTP client over cellular data
  // This uses the modem's data connection instead of WiFi

  // Create HTTP client that uses cellular modem
  HTTPClient http;

  // IMPORTANT: We need to use the modem's network interface
  // The ESP32's WiFi is just for scanning, not for internet

  // Google Geolocation API endpoint
  String url = "https://www.googleapis.com/geolocation/v1/geolocate?key=";
  url += GOOGLE_API_KEY;

  Serial.println(F("[WIFI GEO] Connecting via cellular data..."));

  // NOTE: HTTPClient on ESP32 uses WiFi by default
  // We need to use a different approach - AT commands via modem
  // For now, let's try a simpler approach using WiFiClientSecure with modem

  // Actually, the best solution is to use the modem's built-in HTTP
  // Let me implement that instead

  String response = sendHttpPostViaModem(url, jsonPayload);

  if (response.length() == 0) {
    _lastError = "Modem HTTP request failed";
    Serial.println(F("[WIFI GEO] ✗ Modem HTTP failed"));
    return LocationFix();
  }

  Serial.println(F("[WIFI GEO] Response received:"));
  Serial.println(response);

  // Parse response
  return parseGoogleResponse(response);
}

// Send HTTP POST request via modem AT commands
String WiFiLocator::sendHttpPostViaModem(const String& url, const String& jsonPayload) {
  Serial.println(F("[WIFI GEO] Using modem HTTP client..."));

  // Access the modem serial directly
  // NOTE: This is a workaround - ideally we'd have a modem reference
  HardwareSerial* modemSerial = &Serial1;

  // Step 1: Initialize HTTP service
  modemSerial->println("AT+HTTPTERM");  // Terminate any existing session
  delay(500);

  modemSerial->println("AT+HTTPINIT");  // Initialize HTTP service
  delay(1000);

  // Wait for OK
  String response = "";
  unsigned long start = millis();
  while (millis() - start < 2000) {
    if (modemSerial->available()) {
      response += modemSerial->readString();
    }
  }

  if (response.indexOf("OK") < 0) {
    Serial.println(F("[WIFI GEO] ✗ HTTP init failed"));
    return "";
  }

  Serial.println(F("[WIFI GEO] ✓ HTTP initialized"));

  // Step 2: Set parameters
  modemSerial->println("AT+HTTPPARA=\"CID\",1");  // Use PDP context 1
  delay(500);

  // Set URL
  modemSerial->print("AT+HTTPPARA=\"URL\",\"");
  modemSerial->print(url);
  modemSerial->println("\"");
  delay(500);

  // Set content type
  modemSerial->println("AT+HTTPPARA=\"CONTENT\",\"application/json\"");
  delay(500);

  Serial.println(F("[WIFI GEO] ✓ Parameters set"));

  // Step 3: Set HTTP body (POST data)
  int dataLen = jsonPayload.length();
  modemSerial->print("AT+HTTPDATA=");
  modemSerial->print(dataLen);
  modemSerial->println(",10000");  // 10 second timeout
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
    Serial.println(F("[WIFI GEO] ✗ No DOWNLOAD prompt"));
    modemSerial->println("AT+HTTPTERM");
    return "";
  }

  // Send the JSON payload
  modemSerial->print(jsonPayload);
  delay(1000);

  Serial.println(F("[WIFI GEO] ✓ Data uploaded"));

  // Step 4: Execute HTTP POST
  modemSerial->println("AT+HTTPACTION=1");  // 1 = POST
  delay(5000);                              // Wait for response (can take a few seconds)

  // Read response code
  response = "";
  start = millis();
  while (millis() - start < 10000) {  // 10 second timeout
    while(modemSerial -> available()){
      response += modemSerial-> readString();
    }
    if (response.indexOf("+HTTPACTION:") >= 0) {
      break;
    }
  }

  Serial.println(F("[WIFI GEO] HTTP action response:"));
  Serial.println(response);

  //Parse HTTPACTION line and extract length
  int actionIndex = response.indexOf("+HTTPACTION:");
  if(actionIndex < 0){
    Serial.println(F("[WIFI GEO] ✗ No HTTPACTION line"));
    modemSerial->println("AT+HTTPTERM");
    return "";
  }

  //Example: "+HTTPACTION: 1, 200,93"
  int firstComma = response.indexOf(',', actionIndex);
  int secondComma = response.indexOf(',', firstComma + 1);

  if(firstComma < 0 || secondComma < 0){
    Serial.println(F("[WIFI GEO] ✗ Cound not parse HTTPACTION"));
    modemSerial->println("AT+HTTPTERM");
    return "";
  }

  String statusStr = response.substring(firstComma + 1, secondComma);
  String lenStr = response.substring(secondComma +1);
  statusStr.trim();
  lenStr.trim();

  int statusCode = statusStr.toInt();
  int bodyLen = lenStr.toInt();

  if(statusCode != 200 || bodyLen <= 0){
    Serial.print(F("[WIFI GEO] ✗ HTTP status not OK:"));
    Serial.println(statusCode);
    modemSerial->println("AT+HTTPTERM");
    return "";
  }

  Serial.print(F("[WIFI GEO] ✓ Got HTTP "));
  Serial.print(statusCode);
  Serial.print(F(", length="));
  Serial.println(bodyLen);

  // Step 5: Read HTTP response body
  // Clear any leftover data
  while(modemSerial -> available()) modemSerial->read();

  //Request exacly bodyLen bytes
  modemSerial->print("AT+HTTPREAD=0,");
  modemSerial->println(bodyLen);
  delay(2000);

  // Read the response
  response = "";
  start = millis();
  while (millis() - start < 5000) {
    if (modemSerial->available()) {
      response += modemSerial->readString();
    }
  }

  Serial.println(F("[WIFI GEO] Raw HTTP response:"));
  Serial.println(response);

  // Step 6: Terminate HTTP
  modemSerial->println("AT+HTTPTERM");
  delay(500);

  // Extract JSON from response
  // Response format: +HTTPREAD: <length>\r\n<data>\r\nOK
  int jsonStart = response.indexOf('{');
  int jsonEnd = response.lastIndexOf('}');

  if (jsonStart < 0 || jsonEnd < 0 || jsonEnd <= jsonStart) {
    Serial.println(F("[WIFI GEO] ✗ No JSON in response"));
    return "";
  }

  String jsonResponse = response.substring(jsonStart, jsonEnd + 1);
  jsonResponse.trim();

  return jsonResponse;
}

String WiFiLocator::buildJsonPayload(int numNetworks) {
  // Use ArduinoJson to build payload
  // Allocate JSON document (adjust size if needed)
  StaticJsonDocument<2048> doc;

  // Add WiFi access points array
  JsonArray wifiAccessPoints = doc.createNestedArray("wifiAccessPoints");

  // Add up to 10 strongest networks (Google API limit)
  int count = min(numNetworks, 10);

  for (int i = 0; i < count; i++) {
    JsonObject ap = wifiAccessPoints.createNestedObject();

    // MAC address (BSSID) - required
    ap["macAddress"] = WiFi.BSSIDstr(i);

    // Signal strength - optional but helpful
    ap["signalStrength"] = WiFi.RSSI(i);

    // Channel - optional
    ap["channel"] = WiFi.channel(i);
  }

  // Serialize to string
  String output;
  serializeJson(doc, output);

  return output;
}

LocationFix WiFiLocator::parseGoogleResponse(const String& json) {
  // Parse JSON response from Google
  StaticJsonDocument<1024> doc;

  DeserializationError error = deserializeJson(doc, json);

  if (error) {
    _lastError = "JSON parse error: " + String(error.c_str());
    Serial.print(F("[WIFI GEO] ✗ JSON parse failed: "));
    Serial.println(error.c_str());
    return LocationFix();
  }

  // Extract location
  if (!doc.containsKey("location")) {
    _lastError = "No location in response";
    Serial.println(F("[WIFI GEO] ✗ Response missing 'location' field"));
    return LocationFix();
  }

  float lat = doc["location"]["lat"];
  float lon = doc["location"]["lng"];
  float accuracy = doc["accuracy"] | 100.0f;  // Default to 100m if not present

  // Validate coordinates
  if (lat < -90 || lat > 90 || lon < -180 || lon > 180) {
    _lastError = "Invalid coordinates";
    Serial.println(F("[WIFI GEO] ✗ Invalid coordinates in response"));
    return LocationFix();
  }

  // Create and return LocationFix
  LocationFix location(lat, lon, accuracy, "WIFI");

  return location;
}