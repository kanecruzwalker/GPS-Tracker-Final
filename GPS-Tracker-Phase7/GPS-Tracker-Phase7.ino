// =======================================================================
// GPS TRACKER - DEMO VERSION
// =======================================================================
// Optimized for 3-minute presentation demo
// - Autonomous location updates every 15 seconds
// - BLE always on from boot
// - No command polling - fully autonomous
// =======================================================================

#include "config.h"
#include "modem.h"
#include "wifi_location.h"
#include "cell_location.h"
#include "ble_beacon.h"
#include "storage.h"
#include "http_client.h"

HardwareSerial& ModemSerial = SerialAT;

// =======================================================================
// GLOBAL OBJECTS
// =======================================================================
ModemController modem(Serial1);
WiFiLocator wifiLocator;
CellLocator cellLocator;
TrackerBLEBeacon bleBeacon;
LocationStorage storage;
CloudClient cloud;

// =======================================================================
// STATE VARIABLES
// =======================================================================
bool modemReady = false;
unsigned long lastLocationUpdate = 0;

// Demo mode: Update location every 15 seconds
const unsigned long LOCATION_UPDATE_INTERVAL = 15000;  // 15 seconds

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

  Serial.println("\n==========================================");
  Serial.println("GPS TRACKER - DEMO MODE");
  Serial.println("Auto-update: Every 15 seconds");
  Serial.println("BLE: Always on");
  Serial.println("==========================================\n");
  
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
  
  // Initialize and START BLE beacon immediately
  Serial.println("[SETUP] Initializing BLE beacon...");
  if (bleBeacon.begin()) {
    Serial.println("[SETUP] Starting BLE beacon (always-on mode)...");
    if (bleBeacon.startBeacon(60)) {  // 60 minute timeout (longer than demo)
      Serial.println("[SETUP] ✓ BLE beacon active!");
      
      // Post initial status with BLE active
      CloudStatus status;
      status.bleActive = true;
      status.battery = 85;
      status.signal = modem.getSignalQuality();
      status.isValid = true;
      cloud.postStatus(status);
    }
  }
  
  // Get initial location immediately on boot
  Serial.println("[SETUP] Getting initial location...");
  updateAndPostLocation();
  
  Serial.println("\n==========================================");
  Serial.println("SETUP COMPLETE - Demo mode active!");
  Serial.println("Location updates every 15 seconds");
  Serial.println("BLE beacon broadcasting");
  Serial.println("==========================================\n");
  
  lastLocationUpdate = millis();
}

// =======================================================================
// MAIN LOOP - AUTONOMOUS OPERATION
// =======================================================================
void loop() {
  // Keep BLE beacon running
  bleBeacon.update();
  
  // Check if BLE timed out (restart if needed for demo)
  if (!bleBeacon.isActive()) {
    Serial.println("[LOOP] BLE timed out - restarting for demo...");
    bleBeacon.startBeacon(60);
  }
  
  // Update location every LOCATION_UPDATE_INTERVAL
  if (modemReady && (millis() - lastLocationUpdate >= LOCATION_UPDATE_INTERVAL)) {
    Serial.println("\n[LOOP] ===== AUTO-UPDATE LOCATION =====");
    updateAndPostLocation();
    lastLocationUpdate = millis();
  }
  
  delay(100);
}

// =======================================================================
// UPDATE AND POST LOCATION
// =======================================================================
void updateAndPostLocation() {
  unsigned long startTime = millis();
  
  Serial.println("[UPDATE] Getting WiFi location...");
  
  LocationFix location = wifiLocator.getLocation();
  
  if (location.isValid) {
    Serial.println("[UPDATE] ✓ WiFi location successful!");
    Serial.print("[UPDATE] Lat: "); Serial.println(location.latitude, 6);
    Serial.print("[UPDATE] Lon: "); Serial.println(location.longitude, 6);
    Serial.print("[UPDATE] Accuracy: "); Serial.print(location.accuracy); Serial.println("m");
    
    // Post to cloud immediately
    CloudLocation cloudLoc;
    cloudLoc.latitude = location.latitude;
    cloudLoc.longitude = location.longitude;
    cloudLoc.accuracy = location.accuracy;
    cloudLoc.source = "WIFI";
    cloudLoc.isValid = true;
    
    if (cloud.postLocation(cloudLoc)) {
      unsigned long elapsed = millis() - startTime;
      Serial.print("[UPDATE] ✓ Posted to cloud in ");
      Serial.print(elapsed);
      Serial.println("ms");
    } else {
      Serial.println("[UPDATE] ✗ Failed to post to cloud");
    }
    
    // Save to local storage
    smartSaveLocation(location);
    
  } else {
    Serial.println("[UPDATE] ✗ WiFi location failed");
    
    // Fallback to cell location
    Serial.println("[UPDATE] Trying cell tower fallback...");
    location = cellLocator.getLocation();
    
    if (location.isValid) {
      Serial.println("[UPDATE] ✓ Cell location successful!");
      
      CloudLocation cloudLoc;
      cloudLoc.latitude = location.latitude;
      cloudLoc.longitude = location.longitude;
      cloudLoc.accuracy = location.accuracy;
      cloudLoc.source = "CELL";
      cloudLoc.isValid = true;
      
      cloud.postLocation(cloudLoc);
      smartSaveLocation(location);
    } else {
      Serial.println("[UPDATE] ✗ Cell location also failed");
    }
  }
  
  // Also update status periodically
  static unsigned long lastStatusUpdate = 0;
  if (millis() - lastStatusUpdate > 60000) {  // Every 60 seconds
    CloudStatus status;
    status.bleActive = bleBeacon.isActive();
    status.battery = 85;  // TODO: Real battery reading
    status.signal = modem.getSignalQuality();
    status.isValid = true;
    cloud.postStatus(status);
    lastStatusUpdate = millis();
  }
}

// =======================================================================
// SMART SAVE LOCATION (from Phase 4)
// =======================================================================
void smartSaveLocation(const LocationFix& location) {
  if (!location.isValid) {
    return;
  }
  
  LocationFix lastLocation = storage.loadLocation();
  
  if (!lastLocation.isValid) {
    Serial.println("[STORAGE] First location - saving");
    storage.saveLocation(location);
    return;
  }
  
  float distance = calculateDistance(
    lastLocation.latitude, lastLocation.longitude,
    location.latitude, location.longitude
  );
  
  Serial.print("[STORAGE] Distance from last: ");
  Serial.print(distance, 2);
  Serial.println("m");
  
  float threshold = max(location.accuracy, 50.0f);
  
  if (distance > threshold) {
    Serial.println("[STORAGE] Moved - saving new location");
    storage.saveLocation(location);
  }
}

// =======================================================================
// CALCULATE DISTANCE (Haversine formula)
// =======================================================================
float calculateDistance(float lat1, float lon1, float lat2, float lon2) {
  const float R = 6371000;
  
  float dLat = (lat2 - lat1) * PI / 180.0;
  float dLon = (lon2 - lon1) * PI / 180.0;
  
  float a = sin(dLat/2) * sin(dLat/2) +
            cos(lat1 * PI / 180.0) * cos(lat2 * PI / 180.0) *
            sin(dLon/2) * sin(dLon/2);
  
  float c = 2 * atan2(sqrt(a), sqrt(1-a));
  
  return R * c;
}
