// GPS-Tracker-Phase5.ino - BLE PROXIMITY BEACON
// =======================================================================
// PHASE 5: Add BLE beacon for "hot/cold" proximity finding
// 
// NEW FEATURES:
// - BLE beacon advertising
// - BLE? command - activate beacon for proximity search
// - Hot/cold distance indication via signal strength (RSSI)
// - Auto-timeout to save battery
// - Web app integration for visual finder
// 
// COMPLETE SYSTEM:
// 1. WIFI?/CELL? - Get rough location (32m or 605m)
// 2. Go to general area
// 3. BLE? - Activate beacon
// 4. Use web app - Follow hot/cold to exact location!
// =======================================================================

#include "config.h"
#include "modem.h"
#include "location.h"
#include "storage.h"
#include "wifi_location.h"
#include "cell_location.h"
#include "ble_beacon.h"

// =======================================================================
// Global Objects
// =======================================================================

ModemController modem(SerialAT);
LocationStorage storage;
WiFiLocator wifiLocator;
CellLocator cellLocator;
TrackerBLEBeacon bleBeacon;

// Test phone number
const char* TEST_PHONE = "";  //+19994443434

// Timing
unsigned long lastPollTime = 0;
bool modemReady = false;

// =======================================================================
// Smart Save Helper Function
// =======================================================================

bool smartSaveLocation(const LocationFix& newLocation) {
  if (!storage.hasLocation()) {
    Serial.println(F("[SMART SAVE] No existing location, saving new one"));
    return storage.saveLocation(newLocation);
  }
  
  LocationFix existing = storage.loadLocation();
  
  if (newLocation.isBetterThan(existing)) {
    Serial.println(F("[SMART SAVE] New location is BETTER, updating storage"));
    Serial.print(F("  Old: ")); Serial.print(existing.source);
    Serial.print(F(" ")); Serial.print(existing.accuracy); Serial.println(F("m"));
    Serial.print(F("  New: ")); Serial.print(newLocation.source);
    Serial.print(F(" ")); Serial.print(newLocation.accuracy); Serial.println(F("m"));
    return storage.saveLocation(newLocation);
  } else {
    Serial.println(F("[SMART SAVE] Existing location is BETTER, keeping it"));
    Serial.print(F("  Keeping: ")); Serial.print(existing.source);
    Serial.print(F(" ")); Serial.print(existing.accuracy); Serial.println(F("m"));
    Serial.print(F("  Ignoring: ")); Serial.print(newLocation.source);
    Serial.print(F(" ")); Serial.print(newLocation.accuracy); Serial.println(F("m"));
    return false;
  }
}

// =======================================================================
// SMS Message Handler
// =======================================================================

void handleIncomingSMS(const String& sender, const String& body) {
  Serial.println(F("\n╔════════════════════════════════════════╗"));
  Serial.println(F("║         NEW SMS RECEIVED               ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.print(F("From: "));
  Serial.println(sender);
  Serial.print(F("Message: "));
  Serial.println(body);
  Serial.println(F("════════════════════════════════════════\n"));
  
  String message = body;
  message.toUpperCase();
  message.trim();
  
  if (message.startsWith("\"")) message.remove(0, 1);
  if (message.endsWith("\"")) message.remove(message.length() - 1);
  message.trim();
  
  // =======================================================================
  // Phase 5 Commands - BLE PROXIMITY BEACON
  // =======================================================================
  
  // BLE? - Start BLE beacon (default 30 minutes)
  if (message.indexOf("BLE") >= 0 && message.indexOf("?") >= 0) {
    Serial.println(F("[COMMAND] BLE? - Starting BLE beacon"));
    
    if (bleBeacon.startBeacon(30)) {
      String response = "BLE beacon ON for 30 min\n";
      response += "Device: " + String(BLE_DEVICE_NAME) + "\n";
      response += "Open tracker app to find!\n";
      response += "Send STOP to turn off";
      
      modem.sendSMS(sender, response);
    } else {
      modem.sendSMS(sender, "BLE beacon failed to start");
    }
    
    return;
  }
  
  // BLE <minutes> - Start BLE beacon with custom timeout
  if (message.startsWith("BLE ")) {
    Serial.println(F("[COMMAND] BLE <minutes> - Starting BLE beacon"));
    
    int spacePos = message.indexOf(' ');
    String minutesStr = message.substring(spacePos + 1);
    minutesStr.trim();
    
    int minutes = minutesStr.toInt();
    
    if (minutes < 1 || minutes > 120) {
      modem.sendSMS(sender, "BLE timeout must be 1-120 minutes");
      return;
    }
    
    if (bleBeacon.startBeacon(minutes)) {
      String response = "BLE beacon ON for ";
      response += String(minutes) + " min\n";
      response += "Device: " + String(BLE_DEVICE_NAME) + "\n";
      response += "Open tracker app to find!";
      
      modem.sendSMS(sender, response);
    } else {
      modem.sendSMS(sender, "BLE beacon failed to start");
    }
    
    return;
  }
  
  // STOP - Stop BLE beacon
  if (message.indexOf("STOP") >= 0) {
    Serial.println(F("[COMMAND] STOP - Stopping BLE beacon"));
    
    if (bleBeacon.isActive()) {
      bleBeacon.stopBeacon();
      modem.sendSMS(sender, "BLE beacon stopped");
    } else {
      modem.sendSMS(sender, "BLE beacon was not active");
    }
    
    return;
  }
  
  // =======================================================================
  // Phase 4 Commands - CELL TOWER GEOLOCATION
  // =======================================================================
  
  if (message.indexOf("CELL") >= 0 && message.indexOf("?") >= 0) {
    Serial.println(F("[COMMAND] CELL? - Getting cell tower location"));
    
    modem.sendSMS(sender, "Getting cell location... (~20 sec)");
    
    LocationFix location = cellLocator.getLocation();
    
    if (!location.isValid) {
      String error = "Cell location failed: ";
      error += cellLocator.getLastError();
      modem.sendSMS(sender, error);
      modem.resetSmsMode();
      return;
    }
    
    bool saved = smartSaveLocation(location);
    
    String response = location.toSmsString();
    if (!saved) {
      response += "\n(Kept better prev loc)";
    }
    
    modem.sendSMS(sender, response);
    modem.resetSmsMode();
    return;
  }
  
  // =======================================================================
  // Phase 3 Commands - WIFI GEOLOCATION
  // =======================================================================
  
  if (message.indexOf("WIFI") >= 0 && message.indexOf("?") >= 0) {
    Serial.println(F("[COMMAND] WIFI? - Getting WiFi location"));
    
    modem.sendSMS(sender, "Getting WiFi location... (~30 sec)");
    
    LocationFix location = wifiLocator.getLocation();
    
    if (!location.isValid) {
      String error = "WiFi location failed: ";
      error += wifiLocator.getLastError();
      modem.sendSMS(sender, error);
      modem.resetSmsMode();
      return;
    }
    
    bool saved = smartSaveLocation(location);
    
    String response = location.toSmsString();
    if (!saved) {
      response += "\n(Kept better prev loc)";
    }
    
    modem.sendSMS(sender, response);
    modem.resetSmsMode();
    return;
  }
  
  // =======================================================================
  // Phase 2 Commands - LOCATION STORAGE
  // =======================================================================
  
  if (message.indexOf("LAST") >= 0 && message.indexOf("?") >= 0) {
    Serial.println(F("[COMMAND] LAST? - Getting saved location"));
    
    if (!storage.hasLocation()) {
      modem.sendSMS(sender, "NO LOCATION SAVED YET");
      return;
    }
    
    LocationFix saved = storage.loadLocation();
    String response = saved.toSmsString();
    
    modem.sendSMS(sender, response);
    return;
  }
  
  if (message.startsWith("SAVE")) {
    Serial.println(F("[COMMAND] SAVE - Saving test location"));
    
    int space1 = message.indexOf(' ');
    int space2 = message.indexOf(' ', space1 + 1);
    int space3 = message.indexOf(' ', space2 + 1);
    
    if (space1 < 0 || space2 < 0 || space3 < 0) {
      modem.sendSMS(sender, "SAVE format: SAVE <lat> <lon> <acc>");
      return;
    }
    
    String latStr = message.substring(space1 + 1, space2);
    String lonStr = message.substring(space2 + 1, space3);
    String accStr = message.substring(space3 + 1);
    
    float lat = latStr.toFloat();
    float lon = lonStr.toFloat();
    float acc = accStr.toFloat();
    
    LocationFix testLoc(lat, lon, acc, "MANUAL");
    
    bool saved = smartSaveLocation(testLoc);
    
    if (saved) {
      modem.sendSMS(sender, "Location saved! Try LAST?");
    } else {
      modem.sendSMS(sender, "Not saved - existing location is better");
    }
    
    return;
  }
  
  if (message.indexOf("CLEAR") >= 0) {
    Serial.println(F("[COMMAND] CLEAR - Clearing saved location"));
    storage.clearLocation();
    modem.sendSMS(sender, "Saved location cleared");
    return;
  }
  
  // FORCE WIFI
  if (message.indexOf("FORCE") >= 0 && message.indexOf("WIFI") >= 0) {
    Serial.println(F("[COMMAND] FORCE WIFI - Force saving WiFi location"));
    
    modem.sendSMS(sender, "Force saving WiFi... (~30 sec)");
    
    LocationFix location = wifiLocator.getLocation();
    
    if (!location.isValid) {
      modem.sendSMS(sender, "WiFi location failed");
      modem.resetSmsMode();
      return;
    }
    
    storage.saveLocation(location);
    Serial.println(F("[COMMAND] ✓ Location FORCE saved"));
    
    String response = location.toSmsString();
    response += "\n(FORCE saved)";
    
    modem.sendSMS(sender, response);
    modem.resetSmsMode();
    return;
  }
  
  // FORCE CELL
  if (message.indexOf("FORCE") >= 0 && message.indexOf("CELL") >= 0) {
    Serial.println(F("[COMMAND] FORCE CELL - Force saving cell location"));
    
    modem.sendSMS(sender, "Force saving cell... (~20 sec)");
    
    LocationFix location = cellLocator.getLocation();
    
    if (!location.isValid) {
      modem.sendSMS(sender, "Cell location failed");
      modem.resetSmsMode();
      return;
    }
    
    storage.saveLocation(location);
    Serial.println(F("[COMMAND] ✓ Location FORCE saved"));
    
    String response = location.toSmsString();
    response += "\n(FORCE saved)";
    
    modem.sendSMS(sender, response);
    modem.resetSmsMode();
    return;
  }
  
  // =======================================================================
  // Phase 1 Commands
  // =======================================================================
  
  if (message.indexOf("TEST") >= 0) {
    Serial.println(F("[COMMAND] TEST - Echoing back"));
    modem.sendSMS(sender, "GPS Tracker received: " + message);
    return;
  }
  
  if (message.indexOf("PING") >= 0) {
    Serial.println(F("[COMMAND] PING - Responding"));
    modem.sendSMS(sender, "PONG!");
    return;
  }
  
  if (message.indexOf("STATUS") >= 0) {
    Serial.println(F("[COMMAND] STATUS - Checking status"));
    
    String status = "GPS Tracker Phase 5:\n";
    status += "Modem: OK\n";
    status += "Network: ";
    status += modem.getNetworkStatusString();
    status += "\nSignal: ";
    status += String(modem.getSignalQuality()) + "/31\n";
    
    if (storage.hasLocation()) {
      LocationFix saved = storage.loadLocation();
      status += "Location: " + saved.source + " ";
      status += String((int)saved.accuracy) + "m\n";
    } else {
      status += "Location: NONE\n";
    }
    
    status += "BLE: ";
    if (bleBeacon.isActive()) {
      uint32_t remaining = bleBeacon.getRemainingSeconds();
      status += "ON (" + String(remaining / 60) + "m " + String(remaining % 60) + "s)";
    } else {
      status += "OFF";
    }
    
    modem.sendSMS(sender, status);
    return;
  }
  
  if (message.indexOf("HELP") >= 0) {
    Serial.println(F("[COMMAND] HELP - Listing commands"));
    String help = "GPS Tracker Commands:\n";
    help += "WIFI? - WiFi location\n";
    help += "CELL? - Cell location\n";
    help += "BLE? - Start beacon\n";
    help += "STOP - Stop beacon\n";
    help += "LAST? - Saved location\n";
    help += "STATUS - Device info";
    
    modem.sendSMS(sender, help);
    return;
  }
  
  Serial.println(F("[COMMAND] Unknown command"));
  modem.sendSMS(sender, "Unknown command. Send HELP for list");
}

// =======================================================================
// Setup
// =======================================================================

void setup() {
  Serial.begin(SERIAL_DEBUG_BAUD);
  delay(1000);
  
  Serial.println(F("\n\n"));
  Serial.println(F("╔════════════════════════════════════════╗"));
  Serial.println(F("║  GPS Tracker - Phase 5: BLE Beacon    ║"));
  Serial.println(F("║  Hot/Cold Proximity Finding!           ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  
  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, !LED_ON);
  
  // Initialize storage
  if (!storage.begin()) {
    Serial.println(F("[SETUP] ✗ Storage failed"));
    while (1) { delay(100); }
  }
  
  // Initialize BLE
  if (!bleBeacon.begin()) {
    Serial.println(F("[SETUP] ✗ BLE failed"));
    while (1) { delay(100); }
  }
  
  // Power on modem
  if (!modem.powerOn()) {
    Serial.println(F("[SETUP] ✗ Modem power failed"));
    while (1) { delay(100); }
  }
  
  Serial.println(F("[SETUP] Starting modem serial..."));
  SerialAT.begin(MODEM_BAUDRATE, SERIAL_8N1, MODEM_RX_PIN, MODEM_TX_PIN);
  delay(3000);
  Serial.println(F("[SETUP] ✓ Modem serial ready"));
  
  if (!modem.initialize()) {
    Serial.println(F("[SETUP] ✗ Modem init failed"));
    while (1) { delay(100); }
  }
  
  if (!modem.waitForSim()) {
    Serial.println(F("[SETUP] ✗ SIM not ready"));
    while (1) { delay(100); }
  }
  
  if (!modem.waitForNetwork()) {
    Serial.println(F("[SETUP] ✗ Network failed"));
    while (1) { delay(100); }
  }
  
  modem.printStatus();
  storage.printStatus();
  bleBeacon.printStatus();
  
  modem.setMessageCallback(handleIncomingSMS);
  
  if (strlen(TEST_PHONE) > 0) {
    Serial.println(F("[SETUP] Sending test SMS..."));
    String testMsg = "GPS Tracker Phase 5 Online!\n";
    testMsg += "Commands:\n";
    testMsg += "WIFI? - Get location\n";
    testMsg += "BLE? - Start beacon\n";
    testMsg += "Open tracker app to find!";
    
    if (modem.sendSMS(TEST_PHONE, testMsg)) {
      Serial.println(F("[SETUP] ✓ Test SMS sent"));
    }
  }
  
  digitalWrite(BOARD_LED_PIN, LED_ON);
  
  Serial.println();
  Serial.println(F("╔════════════════════════════════════════╗"));
  Serial.println(F("║       PHASE 5 READY!                   ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  Serial.println(F("COMPLETE TRACKING SYSTEM:"));
  Serial.println(F("  1. WIFI?/CELL? - Get rough location"));
  Serial.println(F("  2. Go to general area"));
  Serial.println(F("  3. BLE? - Start beacon"));
  Serial.println(F("  4. Use web app - Hot/Cold to find!"));
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  BLE? - Start beacon (30 min)"));
  Serial.println(F("  BLE 60 - Start beacon (60 min)"));
  Serial.println(F("  STOP - Stop beacon"));
  Serial.println(F("  WIFI? - WiFi location (32m)"));
  Serial.println(F("  CELL? - Cell location (605m)"));
  Serial.println(F("  STATUS - Full status"));
  Serial.println();
  
  modemReady = true;
}

// =======================================================================
// Main Loop
// =======================================================================

void loop() {
  // Update BLE beacon (handles auto-timeout)
  bleBeacon.update();
  
  // Poll for SMS
  if (modemReady && (millis() - lastPollTime > SMS_POLL_INTERVAL_MS)) {
    Serial.println(F("[POLL] Checking for new SMS..."));
    modem.pollSMS();
    lastPollTime = millis();
  }
  
  delay(100);
}
