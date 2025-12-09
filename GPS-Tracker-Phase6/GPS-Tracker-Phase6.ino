// =======================================================================
// GPS TRACKER - CLOUD VERSION (Phase 2)
// =======================================================================
// Replaces SMS polling with HTTP cloud polling
// Uses Firebase Cloud Functions backend
// =======================================================================

#include "config.h"
#include "modem.h"
#include "wifi_location.h"
#include "cell_location.h"
#include "ble_beacon.h"
#include "storage.h"
#include "http_client.h"  // NEW!

HardwareSerial& ModemSerial = SerialAT;   //Serial AT is #defined as Serial1 in config.h

// =======================================================================
// GLOBAL OBJECTS
// =======================================================================
ModemController modem(Serial1);  // Pass Serial1 to modem
WiFiLocator wifiLocator;
CellLocator cellLocator;
TrackerBLEBeacon bleBeacon;  // Use TrackerBLEBeacon (your class name)
LocationStorage storage;     // Use LocationStorage (your class name)
CloudClient cloud;  // NEW!

// =======================================================================
// STATE VARIABLES
// =======================================================================
bool modemReady = false;
unsigned long lastCloudPoll = 0;
const unsigned long CLOUD_POLL_INTERVAL = 30000;  // 30 seconds

// =======================================================================
// SETUP
// =======================================================================
void setup() {
  Serial.begin(115200);
  delay(2000);
  
  // Bring up the UART for the modem
  SerialAT.begin(MODEM_BAUDRATE, SERIAL_8N1, MODEM_RX_PIN, MODEM_TX_PIN);
  delay(100);

  pinMode(MODEM_DTR_PIN, OUTPUT);
  digitalWrite(MODEM_RESET_PIN, LOW);

  pinMode(MODEM_RESET_PIN, OUTPUT);
  digitalWrite(MODEM_RESET_PIN, HIGH);

  modem.powerOn();


  Serial.println("\n=================================");
  Serial.println("GPS TRACKER - CLOUD VERSION");
  Serial.println("=================================\n");
  
  // Initialize storage
  Serial.println("[SETUP] Initializing storage...");
  storage.begin();
  
  // Initialize modem
  Serial.println("[SETUP] Initializing modem...");
  modemReady = modem.initialize();
  
  if (!modemReady) {
    Serial.println("[SETUP] ERROR: Modem initialization failed!");
    return;
  }
  
  Serial.println("[SETUP] Modem ready!");
  
  // Initialize cloud client
  Serial.println("[SETUP] Initializing cloud client...");
  if (!cloud.begin()) {
    Serial.println("[SETUP] ERROR: Cloud client initialization failed!");
    modemReady = false;
    return;
  }
  
  Serial.println("[SETUP] Cloud client ready!");
  
  // Test cloud connection
  Serial.println("[SETUP] Testing cloud connection...");
  if (cloud.testConnection()) {
    Serial.println("[SETUP] ✓ Cloud connection successful!");
  } else {
    Serial.println("[SETUP] WARNING: Cloud connection test failed");
  }
  
  // Initialize BLE beacon
  Serial.println("[SETUP] Initializing BLE beacon...");
  bleBeacon.begin();
  
  Serial.println("\n=================================");
  Serial.println("SETUP COMPLETE - Ready to poll cloud");
  Serial.println("=================================\n");
  
  lastCloudPoll = millis();
}

// =======================================================================
// MAIN LOOP
// =======================================================================
void loop() {
  // Update BLE beacon state
  bleBeacon.update();
  
  // Poll cloud for commands every 30 seconds
  if (modemReady && (millis() - lastCloudPoll > CLOUD_POLL_INTERVAL)) {
    Serial.println("\n[LOOP] Polling cloud for commands...");
    
    String command = cloud.getLatestCommand();
    
    if (command.length() > 0) {
      Serial.println("[LOOP] Processing command: " + command);
      handleCloudCommand(command);
    } else {
      Serial.println("[LOOP] No pending commands");
    }
    
    lastCloudPoll = millis();
  }
  
  delay(100);
}

// =======================================================================
// HANDLE CLOUD COMMAND
// =======================================================================
void handleCloudCommand(const String& command) {
  Serial.println("\n--- Handling Command: " + command + " ---");
  
  // WIFI LOCATION COMMAND
  if (command == "WIFI") {
    Serial.println("[CMD] Getting WiFi location...");
    
    LocationFix location = wifiLocator.getLocation();
    
    if (location.isValid) {
      Serial.println("[CMD] WiFi location successful!");
      Serial.println("[CMD] Lat: " + String(location.latitude, 6));
      Serial.println("[CMD] Lon: " + String(location.longitude, 6));
      Serial.println("[CMD] Accuracy: " + String(location.accuracy, 2) + "m");
      
      // Post to cloud
      CloudLocation cloudLoc;
      cloudLoc.latitude = location.latitude;
      cloudLoc.longitude = location.longitude;
      cloudLoc.accuracy = location.accuracy;
      cloudLoc.source = "WIFI";
      cloudLoc.isValid = true;
      
      if (cloud.postLocation(cloudLoc)) {
        Serial.println("[CMD] ✓ Location posted to cloud");
      }
      
      // Smart save to storage
      smartSaveLocation(location);
      
    } else {
      Serial.println("[CMD] WiFi location failed");
    }
  }
  
  // CELL LOCATION COMMAND
  else if (command == "CELL") {
    Serial.println("[CMD] Getting cell tower location...");
    
    LocationFix location = cellLocator.getLocation();
    
    if (location.isValid) {
      Serial.println("[CMD] Cell location successful!");
      Serial.println("[CMD] Lat: " + String(location.latitude, 6));
      Serial.println("[CMD] Lon: " + String(location.longitude, 6));
      Serial.println("[CMD] Accuracy: " + String(location.accuracy, 2) + "m");
      
      // Post to cloud
      CloudLocation cloudLoc;
      cloudLoc.latitude = location.latitude;
      cloudLoc.longitude = location.longitude;
      cloudLoc.accuracy = location.accuracy;
      cloudLoc.source = "CELL";
      cloudLoc.isValid = true;
      
      if (cloud.postLocation(cloudLoc)) {
        Serial.println("[CMD] ✓ Location posted to cloud");
      }
      
      // Smart save to storage
      smartSaveLocation(location);
      
    } else {
      Serial.println("[CMD] Cell location failed");
    }
  }
  
  // START BLE BEACON
  else if (command == "BLE_START" || command == "BLE") {
    Serial.println("[CMD] Starting BLE beacon...");
    
    if (bleBeacon.startBeacon()) {  // Use startBeacon() method
      Serial.println("[CMD] ✓ BLE beacon started");
      
      // Post status to cloud
      CloudStatus status;
      status.bleActive = true;
      status.battery = 85;  // TODO: Get real battery level
      status.signal = 31;   // TODO: Get real signal strength
      status.isValid = true;
      
      cloud.postStatus(status);
      
    } else {
      Serial.println("[CMD] BLE beacon start failed");
    }
  }
  
  // STOP BLE BEACON
  else if (command == "BLE_STOP") {
    Serial.println("[CMD] Stopping BLE beacon...");
    
    bleBeacon.stopBeacon();  // Use stopBeacon() method
    Serial.println("[CMD] ✓ BLE beacon stopped");
    
    // Post status to cloud
    CloudStatus status;
    status.bleActive = false;
    status.battery = 85;  // TODO: Get real battery level
    status.signal = 31;   // TODO: Get real signal strength
    status.isValid = true;
    
    cloud.postStatus(status);
  }
  
  // STATUS COMMAND
  else if (command == "STATUS") {
    Serial.println("[CMD] Getting status...");
    
    // Get battery and signal (placeholder values for now)
    CloudStatus status;
    status.battery = 85;  // TODO: Implement getBatteryLevel()
    status.signal = 31;   // TODO: Implement getSignalStrength()
    status.bleActive = bleBeacon.isActive();
    status.isValid = true;
    
    if (cloud.postStatus(status)) {
      Serial.println("[CMD] ✓ Status posted to cloud");
    }
  }
  
  else {
    Serial.println("[CMD] Unknown command: " + command);
  }
  
  Serial.println("--- Command Complete ---\n");
}

// =======================================================================
// SMART SAVE LOCATION (from Phase 4)
// =======================================================================
void smartSaveLocation(const LocationFix& location) {
  if (!location.isValid) {
    return;
  }
  
  // Get last saved location
  LocationFix lastLocation = storage.loadLocation();  // Use loadLocation() method
  
  // If no previous location, always save
  if (!lastLocation.isValid) {
    Serial.println("[STORAGE] First location - saving");
    storage.saveLocation(location);
    return;
  }
  
  // Calculate distance from last location
  float distance = calculateDistance(
    lastLocation.latitude, lastLocation.longitude,
    location.latitude, location.longitude
  );
  
  Serial.println("[STORAGE] Distance from last: " + String(distance, 2) + "m");
  
  // Save if moved more than accuracy threshold
  float threshold = max(location.accuracy, 50.0f);  // At least 50m
  
  if (distance > threshold) {
    Serial.println("[STORAGE] Moved " + String(distance, 2) + "m - saving");
    storage.saveLocation(location);
  } else {
    Serial.println("[STORAGE] Too close - skipping save");
  }
}

// =======================================================================
// CALCULATE DISTANCE (Haversine formula)
// =======================================================================
float calculateDistance(float lat1, float lon1, float lat2, float lon2) {
  const float R = 6371000; // Earth radius in meters
  
  float dLat = (lat2 - lat1) * PI / 180.0;
  float dLon = (lon2 - lon1) * PI / 180.0;
  
  float a = sin(dLat/2) * sin(dLat/2) +
            cos(lat1 * PI / 180.0) * cos(lat2 * PI / 180.0) *
            sin(dLon/2) * sin(dLon/2);
  
  float c = 2 * atan2(sqrt(a), sqrt(1-a));
  
  return R * c;
}
