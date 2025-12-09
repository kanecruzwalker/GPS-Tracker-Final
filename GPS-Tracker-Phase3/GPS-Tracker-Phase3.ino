// GPS-Tracker-Phase3.ino - WIFI GEOLOCATION
// =======================================================================
// PHASE 3: Add WiFi-based geolocation using Google API
// 
// NEW FEATURES:
// - WiFi network scanning
// - Google Geolocation API integration
// - WIFI? command - get current location (20m accuracy!)
// - Auto-save to storage
// - Works indoors where GPS fails!
// 
// TESTS:
// 1. Send "WIFI?" → Device scans WiFi → Returns location
// 2. Check accuracy → Should be 20-50m
// 3. Send "LAST?" → Location persisted!
// =======================================================================

#include "config.h"
#include "modem.h"
#include "location.h"
#include "storage.h"
#include "wifi_location.h"

// =======================================================================
// Global Objects
// =======================================================================

ModemController modem(SerialAT);
LocationStorage storage;
WiFiLocator wifiLocator;

// Test phone number (SET THIS TO YOUR PHONE!)
const char* TEST_PHONE = "";  // Your number! EX: "+12223334444"

// Timing
unsigned long lastPollTime = 0;
bool modemReady = false;

// =======================================================================
// SMS Message Handler
// =======================================================================
// Called when a new SMS is received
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
  
  // Remove quotes if present
  if (message.startsWith("\"")) message.remove(0, 1);
  if (message.endsWith("\"")) message.remove(message.length() - 1);
  message.trim();
  
  // =======================================================================
  // Phase 3 Commands - WIFI GEOLOCATION
  // =======================================================================
  
  // WIFI? - Get WiFi-based location
  if (message.indexOf("WIFI") >= 0 && message.indexOf("?") >= 0) {
    Serial.println(F("[COMMAND] WIFI? - Getting WiFi location"));
    
    // Send progress message
    modem.sendSMS(sender, "Getting WiFi location... (~30 sec)");
    
    // Get location
    LocationFix location = wifiLocator.getLocation();
    
    if (!location.isValid) {
      String error = "WiFi location failed: ";
      error += wifiLocator.getLastError();
      modem.sendSMS(sender, error);
      
      // Reset SMS mode after WiFi operations
      modem.resetSmsMode();
      return;
    }
    
    // Save location to storage
    if (storage.saveLocation(location)) {
      Serial.println(F("[COMMAND] ✓ Location saved to storage"));
    }
    
    // Send location to user
    String response = location.toSmsString();
    modem.sendSMS(sender, response);
    
    // Reset SMS mode after WiFi operations
    modem.resetSmsMode();
    return;
  }
  
  // =======================================================================
  // Phase 2 Commands (Still Working)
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
  
  // SAVE <lat> <lon> <acc> - Manually save test location
  if (message.startsWith("SAVE")) {
    Serial.println(F("[COMMAND] SAVE - Saving test location"));
    
    // Parse coordinates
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
    
    Serial.print(F("  Lat: ")); Serial.println(lat, 6);
    Serial.print(F("  Lon: ")); Serial.println(lon, 6);
    Serial.print(F("  Acc: ")); Serial.print(acc); Serial.println(F("m"));
    
    LocationFix testLoc(lat, lon, acc, "MANUAL");
    
    if (storage.saveLocation(testLoc)) {
      modem.sendSMS(sender, "Location saved! Try LAST?");
    } else {
      modem.sendSMS(sender, "Failed to save location");
    }
    
    return;
  }
  
  // CLEAR - Clear saved location
  if (message.indexOf("CLEAR") >= 0) {
    Serial.println(F("[COMMAND] CLEAR - Clearing saved location"));
    storage.clearLocation();
    modem.sendSMS(sender, "Saved location cleared");
    return;
  }
  
  // =======================================================================
  // Phase 1 Commands (Still Working)
  // =======================================================================
  
  // TEST command
  if (message.indexOf("TEST") >= 0) {
    Serial.println(F("[COMMAND] TEST - Echoing back"));
    modem.sendSMS(sender, "GPS Tracker received: " + message);
    return;
  }
  
  // PING command
  if (message.indexOf("PING") >= 0) {
    Serial.println(F("[COMMAND] PING - Responding"));
    modem.sendSMS(sender, "PONG!");
    return;
  }
  
  // STATUS command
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
    status += storage.hasLocation() ? "HAS LOCATION" : "NO LOCATION";
    
    modem.sendSMS(sender, status);
    return;
  }
  
  // HELP command
  if (message.indexOf("HELP") >= 0) {
    Serial.println(F("[COMMAND] HELP - Listing commands"));
    String help = "GPS Tracker Commands:\n";
    help += "WIFI? - Get WiFi location\n";
    help += "LAST? - Get saved location\n";
    help += "STATUS - Device status\n";
    help += "HELP - Command list";
    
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
  // Start serial
  Serial.begin(SERIAL_DEBUG_BAUD);
  delay(1000);
  
  // Print banner
  Serial.println(F("\n\n"));
  Serial.println(F("╔════════════════════════════════════════╗"));
  Serial.println(F("║   GPS Tracker - Phase 3: WiFi Geo     ║"));
  Serial.println(F("║   Testing: WiFi Geolocation            ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  
  // Configure LED
  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, !LED_ON);
  
  // Initialize storage
  if (!storage.begin()) {
    Serial.println(F("[SETUP] ✗ Storage initialization failed"));
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(50);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(50);
    }
  }
  
  // Power on modem
  if (!modem.powerOn()) {
    Serial.println(F("[SETUP] ✗ Modem power on failed"));
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(100);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(100);
    }
  }
  
  // Initialize modem serial
  Serial.println(F("[SETUP] Starting modem serial..."));
  SerialAT.begin(MODEM_BAUDRATE, SERIAL_8N1, MODEM_RX_PIN, MODEM_TX_PIN);
  delay(3000);
  Serial.println(F("[SETUP] ✓ Modem serial ready"));
  
  // Initialize modem
  if (!modem.initialize()) {
    Serial.println(F("[SETUP] ✗ Modem initialization failed"));
    Serial.print(F("[SETUP] Error: "));
    Serial.println(modem.getLastError());
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(200);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(200);
    }
  }
  
  // Wait for SIM
  if (!modem.waitForSim()) {
    Serial.println(F("[SETUP] ✗ SIM card not ready"));
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(300);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(300);
    }
  }
  
  // Wait for network
  if (!modem.waitForNetwork()) {
    Serial.println(F("[SETUP] ✗ Network registration failed"));
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(500);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(500);
    }
  }
  
  // Print status
  modem.printStatus();
  storage.printStatus();
  
  // Set SMS callback
  modem.setMessageCallback(handleIncomingSMS);
  
  // Send test SMS
  if (strlen(TEST_PHONE) > 0) {
    Serial.println(F("[SETUP] Sending test SMS..."));
    String testMsg = "GPS Tracker Phase 3 Online!\n";
    testMsg += "Try: WIFI?, LAST?, HELP";
    
    if (modem.sendSMS(TEST_PHONE, testMsg)) {
      Serial.println(F("[SETUP] ✓ Test SMS sent"));
    }
  }
  
  // Setup complete
  digitalWrite(BOARD_LED_PIN, LED_ON);
  
  Serial.println();
  Serial.println(F("╔════════════════════════════════════════╗"));
  Serial.println(F("║         PHASE 3 READY!                 ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  Serial.println(F("NEW Commands (Phase 3):"));
  Serial.println(F("  WIFI?  - Get WiFi location (20m accuracy!)"));
  Serial.println();
  Serial.println(F("Previous Commands:"));
  Serial.println(F("  LAST?  - Get saved location"));
  Serial.println(F("  STATUS - Device status"));
  Serial.println(F("  HELP   - Command list"));
  Serial.println();
  
  modemReady = true;
}

// =======================================================================
// Main Loop
// =======================================================================

void loop() {
  // Poll for SMS
  if (modemReady && (millis() - lastPollTime > SMS_POLL_INTERVAL_MS)) {
    Serial.println(F("[POLL] Checking for new SMS..."));
    modem.pollSMS();
    lastPollTime = millis();
  }
  
  delay(100);
}
