// GPS-Tracker-Phase2.ino - LOCATION STORAGE
// =======================================================================
// PHASE 2: Add persistent location storage using ESP32 flash memory
// 
// NEW FEATURES:
// - Locations saved to flash (survive reboot/power loss)
// - LAST? command - retrieve saved location
// - SAVE command - manually save test location
// - Automatic persistence (ready for Phase 3)
// 
// TESTS:
// 1. Send "SAVE 32.7958 -117.0370 20" → Location saved
// 2. Reboot device → Power cycle
// 3. Send "LAST?" → Location restored! ✅
// =======================================================================

#include "config.h"
#include "modem.h"
#include "location.h"
#include "storage.h"

// =======================================================================
// Global Objects
// =======================================================================

ModemController modem(SerialAT);
LocationStorage storage;

// Test phone number (SET THIS TO YOUR PHONE!)
const char* TEST_PHONE = "";  // Your number! Ex +16193435566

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
  // Phase 2 Commands - LOCATION STORAGE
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
  // Example: "SAVE 32.7958 -117.0370 20"
  if (message.startsWith("SAVE")) {
    Serial.println(F("[COMMAND] SAVE - Saving test location"));
    
    // Parse coordinates from message
    // Format: "SAVE lat lon acc"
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
    
    // Create and save location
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
  
  // TEST command - echo back
  if (message.indexOf("TEST") >= 0) {
    Serial.println(F("[COMMAND] TEST - Echoing back"));
    modem.sendSMS(sender, "GPS Tracker received: " + message);
    return;
  }
  
  // PING command - respond with PONG
  if (message.indexOf("PING") >= 0) {
    Serial.println(F("[COMMAND] PING - Responding"));
    modem.sendSMS(sender, "PONG!");
    return;
  }
  
  // STATUS command - modem health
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
  
  // HELP command - list commands
  if (message.indexOf("HELP") >= 0) {
    Serial.println(F("[COMMAND] HELP - Listing commands"));
    String help = "GPS Tracker Commands:\n";
    help += "LAST? - Get saved location\n";
    help += "SAVE <lat> <lon> <acc> - Save test location\n";
    help += "STATUS - Device status\n";
    help += "TEST - Echo test\n";
    help += "PING - Respond PONG\n";
    help += "CLEAR - Clear location";
    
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
  // Start serial for debugging
  Serial.begin(SERIAL_DEBUG_BAUD);
  delay(1000);
  
  // Print banner
  Serial.println(F("\n\n"));
  Serial.println(F("╔════════════════════════════════════════╗"));
  Serial.println(F("║   GPS Tracker - Phase 2: Storage      ║"));
  Serial.println(F("║   Testing: Location Persistence        ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  
  // Configure LED
  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, !LED_ON);  // Start with LED off
  
  // =======================================================================
  // Step 1: Initialize Storage (NEW!)
  // =======================================================================
  
  if (!storage.begin()) {
    Serial.println(F("[SETUP] ✗ Storage initialization failed"));
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(50);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(50);
    }
  }
  
  // =======================================================================
  // Step 2: Power On Modem
  // =======================================================================
  
  if (!modem.powerOn()) {
    Serial.println(F("[SETUP] ✗ Modem power on failed"));
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(100);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(100);
    }
  }
  
  // =======================================================================
  // Step 3: Initialize Serial Communication with Modem
  // =======================================================================
  
  Serial.println(F("[SETUP] Starting modem serial..."));
  SerialAT.begin(MODEM_BAUDRATE, SERIAL_8N1, MODEM_RX_PIN, MODEM_TX_PIN);
  delay(3000);  // Let serial stabilize
  Serial.println(F("[SETUP] ✓ Modem serial ready"));
  
  // =======================================================================
  // Step 4: Initialize Modem (AT commands)
  // =======================================================================
  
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
  
  // =======================================================================
  // Step 5: Wait for SIM Card
  // =======================================================================
  
  if (!modem.waitForSim()) {
    Serial.println(F("[SETUP] ✗ SIM card not ready"));
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(300);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(300);
    }
  }
  
  // =======================================================================
  // Step 6: Wait for Network Registration
  // =======================================================================
  
  if (!modem.waitForNetwork()) {
    Serial.println(F("[SETUP] ✗ Network registration failed"));
    while (1) {
      digitalWrite(BOARD_LED_PIN, LED_ON);
      delay(500);
      digitalWrite(BOARD_LED_PIN, !LED_ON);
      delay(500);
    }
  }
  
  // =======================================================================
  // Step 7: Print Status
  // =======================================================================
  
  modem.printStatus();
  storage.printStatus();
  
  // =======================================================================
  // Step 8: Set SMS Callback
  // =======================================================================
  
  modem.setMessageCallback(handleIncomingSMS);
  
  // =======================================================================
  // Step 9: Send Test SMS (if phone number configured)
  // =======================================================================
  
  if (strlen(TEST_PHONE) > 0) {
    Serial.println(F("[SETUP] Sending test SMS..."));
    String testMsg = "GPS Tracker Phase 2 Online!\n";
    testMsg += "Commands: LAST?, SAVE, STATUS, HELP";
    
    if (modem.sendSMS(TEST_PHONE, testMsg)) {
      Serial.println(F("[SETUP] ✓ Test SMS sent"));
    } else {
      Serial.println(F("[SETUP] ✗ Test SMS failed"));
    }
  } else {
    Serial.println(F("[SETUP] No test phone configured"));
  }
  
  // =======================================================================
  // Setup Complete
  // =======================================================================
  
  digitalWrite(BOARD_LED_PIN, LED_ON);  // Turn on LED = ready
  
  Serial.println();
  Serial.println(F("╔════════════════════════════════════════╗"));
  Serial.println(F("║         PHASE 2 READY!                 ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  Serial.println(F("NEW Commands (Phase 2):"));
  Serial.println(F("  LAST?           - Get saved location"));
  Serial.println(F("  SAVE lat lon acc - Save test location"));
  Serial.println(F("  CLEAR           - Clear saved location"));
  Serial.println();
  Serial.println(F("Previous Commands (Phase 1):"));
  Serial.println(F("  TEST   - Echo test"));
  Serial.println(F("  PING   - Respond with PONG"));
  Serial.println(F("  STATUS - Modem & storage status"));
  Serial.println(F("  HELP   - Command list"));
  Serial.println();
  
  modemReady = true;
}

// =======================================================================
// Main Loop
// =======================================================================

void loop() {
  // Poll for SMS every 3 seconds
  if (modemReady && (millis() - lastPollTime > SMS_POLL_INTERVAL_MS)) {
    Serial.println(F("[POLL] Checking for new SMS..."));
    modem.pollSMS();
    lastPollTime = millis();
  }
  
  delay(100);
}
