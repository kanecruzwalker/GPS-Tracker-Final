// GPS-Tracker-Phase4-Smart.ino - INTELLIGENT LOCATION STORAGE
// =======================================================================
// PHASE 4 IMPROVEMENT: Smart location saving
// 
// SMART SAVE LOGIC:
// - Only save new location if it's BETTER than existing one
// - Considers: accuracy, source quality, freshness
// - Keeps your best location data!
// =======================================================================

#include "config.h"
#include "modem.h"
#include "location.h"
#include "storage.h"
#include "wifi_location.h"
#include "cell_location.h"

// =======================================================================
// Global Objects
// =======================================================================

ModemController modem(SerialAT);
LocationStorage storage;
WiFiLocator wifiLocator;
CellLocator cellLocator;

// Test phone number
const char* TEST_PHONE = ""; // Your phone number EX: +1222333444

// Timing
unsigned long lastPollTime = 0;
bool modemReady = false;

// =======================================================================
// Smart Save Helper Function
// =======================================================================

bool smartSaveLocation(const LocationFix& newLocation) {
  // If storage has no location, save immediately
  if (!storage.hasLocation()) {
    Serial.println(F("[SMART SAVE] No existing location, saving new one"));
    return storage.saveLocation(newLocation);
  }
  
  // Load existing location
  LocationFix existing = storage.loadLocation();
  
  // Compare using isBetterThan logic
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
    return false;  // Didn't save, but not an error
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
  
  // Clean up message
  String message = body;
  message.toUpperCase();
  message.trim();
  
  if (message.startsWith("\"")) message.remove(0, 1);
  if (message.endsWith("\"")) message.remove(message.length() - 1);
  message.trim();
  
  // =======================================================================
  // Phase 4 Commands - CELL TOWER GEOLOCATION
  // =======================================================================
  
  // CELL? - Get cell tower-based location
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
    
    // Smart save - only if better than existing
    bool saved = smartSaveLocation(location);
    
    if (saved) {
      Serial.println(F("[COMMAND] ✓ Location saved (better than previous)"));
    } else {
      Serial.println(F("[COMMAND] ⊘ Location not saved (keeping better previous location)"));
    }
    
    String response = location.toSmsString();
    
    // Add note if not saved
    if (!saved) {
      response += "\n(Kept better prev loc)";
    }
    
    modem.sendSMS(sender, response);
    
    modem.resetSmsMode();
    return;
  }
  
  // =======================================================================
  // Phase 3 Commands
  // =======================================================================
  
  // WIFI? - Get WiFi-based location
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
    
    // Smart save - only if better than existing
    bool saved = smartSaveLocation(location);
    
    if (saved) {
      Serial.println(F("[COMMAND] ✓ Location saved (better than previous)"));
    } else {
      Serial.println(F("[COMMAND] ⊘ Location not saved (keeping better previous location)"));
    }
    
    String response = location.toSmsString();
    
    // Add note if not saved
    if (!saved) {
      response += "\n(Kept better prev loc)";
    }
    
    modem.sendSMS(sender, response);
    
    modem.resetSmsMode();
    return;
  }
  
  // =======================================================================
  // Phase 2 Commands
  // =======================================================================
  
  // LAST? - Get saved location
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
  
  // SAVE <lat> <lon> <acc>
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
    
    // Smart save - only if better
    bool saved = smartSaveLocation(testLoc);
    
    if (saved) {
      modem.sendSMS(sender, "Location saved! Try LAST?");
    } else {
      modem.sendSMS(sender, "Not saved - existing location is better");
    }
    
    return;
  }
  
  // CLEAR
  if (message.indexOf("CLEAR") >= 0) {
    Serial.println(F("[COMMAND] CLEAR - Clearing saved location"));
    storage.clearLocation();
    modem.sendSMS(sender, "Saved location cleared");
    return;
  }
  
  // FORCE? - Force save last location (override smart save)
  if (message.indexOf("FORCE") >= 0 && message.indexOf("?") >= 0) {
    Serial.println(F("[COMMAND] FORCE? - Show what 'FORCE WIFI' or 'FORCE CELL' would do"));
    modem.sendSMS(sender, "Use: FORCE WIFI or FORCE CELL to force-save location");
    return;
  }
  
  // FORCE WIFI - Force WiFi location save
  if (message.indexOf("FORCE") >= 0 && message.indexOf("WIFI") >= 0) {
    Serial.println(F("[COMMAND] FORCE WIFI - Force saving WiFi location"));
    
    modem.sendSMS(sender, "Force saving WiFi... (~30 sec)");
    
    LocationFix location = wifiLocator.getLocation();
    
    if (!location.isValid) {
      modem.sendSMS(sender, "WiFi location failed");
      modem.resetSmsMode();
      return;
    }
    
    // Force save - bypass smart save logic
    storage.saveLocation(location);
    Serial.println(F("[COMMAND] ✓ Location FORCE saved"));
    
    String response = location.toSmsString();
    response += "\n(FORCE saved)";
    
    modem.sendSMS(sender, response);
    modem.resetSmsMode();
    return;
  }
  
  // FORCE CELL - Force cell location save
  if (message.indexOf("FORCE") >= 0 && message.indexOf("CELL") >= 0) {
    Serial.println(F("[COMMAND] FORCE CELL - Force saving cell location"));
    
    modem.sendSMS(sender, "Force saving cell... (~20 sec)");
    
    LocationFix location = cellLocator.getLocation();
    
    if (!location.isValid) {
      modem.sendSMS(sender, "Cell location failed");
      modem.resetSmsMode();
      return;
    }
    
    // Force save - bypass smart save logic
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
  
  // TEST
  if (message.indexOf("TEST") >= 0) {
    Serial.println(F("[COMMAND] TEST - Echoing back"));
    modem.sendSMS(sender, "GPS Tracker received: " + message);
    return;
  }
  
  // PING
  if (message.indexOf("PING") >= 0) {
    Serial.println(F("[COMMAND] PING - Responding"));
    modem.sendSMS(sender, "PONG!");
    return;
  }
  
  // STATUS
  if (message.indexOf("STATUS") >= 0) {
    Serial.println(F("[COMMAND] STATUS - Checking modem"));
    
    String status = "GPS Tracker Status:\n";
    status += "Modem: OK\n";
    status += "SIM: ";
    status += modem.isSimReady() ? "READY\n" : "NOT READY\n";
    status += "Network: ";
    status += modem.getNetworkStatusString();
    status += "\nSignal: ";
    int signal = modem.getSignalQuality();
    status += String(signal) + "/31\n";
    status += "Storage: ";
    
    if (storage.hasLocation()) {
      LocationFix saved = storage.loadLocation();
      status += saved.source + " ";
      status += String((int)saved.accuracy) + "m";
    } else {
      status += "NO LOCATION";
    }
    
    modem.sendSMS(sender, status);
    return;
  }
  
  // HELP
  if (message.indexOf("HELP") >= 0) {
    Serial.println(F("[COMMAND] HELP - Listing commands"));
    String help = "GPS Tracker Commands:\n";
    help += "WIFI? - WiFi loc (20m)\n";
    help += "CELL? - Cell loc (500m)\n";
    help += "LAST? - Best saved loc\n";
    help += "FORCE WIFI/CELL - Force save\n";
    help += "STATUS - Device info";
    
    modem.sendSMS(sender, help);
    return;
  }
  
  // Unknown command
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
  Serial.println(F("║   GPS Tracker - Phase 4: Smart Save   ║"));
  Serial.println(F("║   Intelligent Location Storage         ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  
  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, !LED_ON);
  
  // Initialize storage
  if (!storage.begin()) {
    Serial.println(F("[SETUP] ✗ Storage failed"));
    while (1) { delay(100); }
  }
  
  // Power on modem
  if (!modem.powerOn()) {
    Serial.println(F("[SETUP] ✗ Modem power failed"));
    while (1) { delay(100); }
  }
  
  // Initialize modem serial
  Serial.println(F("[SETUP] Starting modem serial..."));
  SerialAT.begin(MODEM_BAUDRATE, SERIAL_8N1, MODEM_RX_PIN, MODEM_TX_PIN);
  delay(3000);
  Serial.println(F("[SETUP] ✓ Modem serial ready"));
  
  // Initialize modem
  if (!modem.initialize()) {
    Serial.println(F("[SETUP] ✗ Modem init failed"));
    while (1) { delay(100); }
  }
  
  // Wait for SIM
  if (!modem.waitForSim()) {
    Serial.println(F("[SETUP] ✗ SIM not ready"));
    while (1) { delay(100); }
  }
  
  // Wait for network
  if (!modem.waitForNetwork()) {
    Serial.println(F("[SETUP] ✗ Network failed"));
    while (1) { delay(100); }
  }
  
  modem.printStatus();
  storage.printStatus();
  
  modem.setMessageCallback(handleIncomingSMS);
  
  // Send test SMS
  if (strlen(TEST_PHONE) > 0) {
    Serial.println(F("[SETUP] Sending test SMS..."));
    String testMsg = "GPS Tracker Phase 4 Smart Save!\n";
    testMsg += "Try: WIFI?, CELL?, LAST?\n";
    testMsg += "Smart save keeps best location!";
    
    if (modem.sendSMS(TEST_PHONE, testMsg)) {
      Serial.println(F("[SETUP] ✓ Test SMS sent"));
    }
  }
  
  digitalWrite(BOARD_LED_PIN, LED_ON);
  
  Serial.println();
  Serial.println(F("╔════════════════════════════════════════╗"));
  Serial.println(F("║      PHASE 4 SMART SAVE READY!         ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  Serial.println(F("SMART SAVE FEATURES:"));
  Serial.println(F("  - Auto-saves BEST location"));
  Serial.println(F("  - Considers accuracy + source"));
  Serial.println(F("  - WiFi beats Cell (if more accurate)"));
  Serial.println(F("  - Use FORCE WIFI/CELL to override"));
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  WIFI?  - WiFi location"));
  Serial.println(F("  CELL?  - Cell location"));
  Serial.println(F("  LAST?  - Best saved location"));
  Serial.println(F("  FORCE WIFI - Force save WiFi"));
  Serial.println(F("  FORCE CELL - Force save Cell"));
  Serial.println(F("  HELP   - Full command list"));
  Serial.println();
  
  modemReady = true;
}

// =======================================================================
// Main Loop
// =======================================================================

void loop() {
  if (modemReady && (millis() - lastPollTime > SMS_POLL_INTERVAL_MS)) {
    Serial.println(F("[POLL] Checking for new SMS..."));
    modem.pollSMS();
    lastPollTime = millis();
  }
  
  delay(100);
}
