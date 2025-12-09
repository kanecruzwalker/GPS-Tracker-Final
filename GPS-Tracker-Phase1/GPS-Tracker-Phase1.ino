// GPS-Tracker-Phase1.ino - FOUNDATION: Modem & SMS Only
// =======================================================================
// PHASE 1: Get modem working and test SMS send/receive
// 
// GOAL: Verify hardware works, SMS communication is reliable
// 
// TESTS:
// 1. Serial Monitor shows modem boot sequence
// 2. Send SMS "TEST" → Receive echo response
// 3. Verify SMS received successfully
// =======================================================================

#include "config.h"
#include "modem.h"
#include "location.h"

// =======================================================================
// Global Objects
// =======================================================================

ModemController modem(SerialAT);

// Test phone number (SET THIS TO YOUR PHONE!)
const char* TEST_PHONE = "";  // e.g., "+16195551234"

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
  // Phase 1 Commands (Testing Only)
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

    //Modem + SIM
    status += "Modem: ";
    status += modem.isReady() ? "OK" : "NOT READY";
    status += "\nSIM: ";
    status += modem.isSimReady() ? "READY" : "NOT READY";

    //Network type + registration details
    status += "\nNetwork: ";
    status += modem.getNetworkStatusString();

    //Operator 
    String op = modem.getOperatorName();
    status += "\nOperator: ";
    status += (op.length() > 0 ? op : "UNKNOWN");

    //Signal 
    int signal = modem.getSignalQuality();
    status += "\nSignal: ";
    if(signal >= 0){
      status += String(signal) + "/31";
    }else{
      status += "UNKNOWN";
    }

    modem.sendSMS(sender,status);
    return;




    // status += "Modem: OK\n";
    // status += "Network: ";
    // status += modem.isNetworkRegistered() ? "REGISTERED" : "NOT REGISTERED";
    // status += "\nSignal: ";
    // int signal = modem.getSignalQuality();
    // status += String(signal) + "/31";
    
    // modem.sendSMS(sender, status);
    // return;
  }
  
  // Unknown command
  Serial.println(F("[COMMAND] Unknown command"));
  modem.sendSMS(sender, "Unknown command. Try: TEST, PING, STATUS");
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
  Serial.println(F("║   GPS Tracker - Phase 1: Foundation   ║"));
  Serial.println(F("║   Testing: Modem & SMS Only            ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  
  // Configure LED
  pinMode(BOARD_LED_PIN, OUTPUT);
  digitalWrite(BOARD_LED_PIN, !LED_ON);  // Start with LED off
  
  // =======================================================================
  // Step 1: Power On Modem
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
  // Step 2: Initialize Serial Communication with Modem
  // =======================================================================
  
  Serial.println(F("[SETUP] Starting modem serial..."));
  SerialAT.begin(MODEM_BAUDRATE, SERIAL_8N1, MODEM_RX_PIN, MODEM_TX_PIN);
  delay(3000);  // Let serial stabilize
  Serial.println(F("[SETUP] ✓ Modem serial ready"));
  
  // =======================================================================
  // Step 3: Initialize Modem (AT commands)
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
  // Step 4: Wait for SIM Card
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
  // Step 5: Wait for Network Registration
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
  // Step 6: Print Status
  // =======================================================================
  
  modem.printStatus();
  
  // =======================================================================
  // Step 7: Set SMS Callback
  // =======================================================================
  
  modem.setMessageCallback(handleIncomingSMS);
  
  // =======================================================================
  // Step 8: Send Test SMS (if phone number configured)
  // =======================================================================
  
  if (strlen(TEST_PHONE) > 0) {
    Serial.println(F("[SETUP] Sending test SMS..."));
    if (modem.sendSMS(TEST_PHONE, "GPS Tracker Phase 1 Online!")) {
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
  Serial.println(F("║         PHASE 1 READY!                 ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  Serial.println();
  Serial.println(F("Send SMS commands:"));
  Serial.println(F("  TEST   - Echo test"));
  Serial.println(F("  PING   - Respond with PONG"));
  Serial.println(F("  STATUS - Modem status"));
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
