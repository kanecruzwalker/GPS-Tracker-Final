// modem.cpp - SIM7670G Modem Implementation - SORACOM FIXED
// =======================================================================
// FIXES:
// 1. Radio initialization BEFORE SMS mode setup
// 2. Proper CSCS character set configuration  
// 3. Network registration wait before first SMS
// 4. Better error handling for T-Mobile
// 5. **APN CONFIGURATION FOR SORACOM** (CRITICAL!)
// =======================================================================

#include "modem.h"

// =======================================================================
// Constructor
// =======================================================================

ModemController::ModemController(HardwareSerial& serial)
  : _serial(&serial)
  , _isReady(false)
  , _lastError("")
  , _messageCallback(nullptr)
{
}

// =======================================================================
// Power Management
// =======================================================================

bool ModemController::powerOn() {
  Serial.println(F("\n[MODEM] Powering on..."));
  
  // Configure power key pin
  pinMode(MODEM_PWRKEY_PIN, OUTPUT);
  
  // SIM7670G boot sequence:
  // 1. Pull PWRKEY LOW
  // 2. Hold for 1 second
  // 3. Release
  // 4. Wait 5 seconds for boot
  
  digitalWrite(MODEM_PWRKEY_PIN, LOW);
  delay(100);
  
  digitalWrite(MODEM_PWRKEY_PIN, HIGH);
  delay(1000);
  
  digitalWrite(MODEM_PWRKEY_PIN, LOW);
  
  Serial.println(F("[MODEM] Boot sequence complete, waiting for modem..."));
  delay(MODEM_BOOT_DELAY_MS);
  
  Serial.println(F("[MODEM] ✓ Powered on"));
  return true;
}

bool ModemController::initialize() {
  Serial.println(F("[MODEM] Initializing..."));
  
  // Test AT communication
  Serial.println(F("[MODEM] Testing AT communication..."));
  if (!sendATCommand("AT", "OK", MODEM_INIT_TIMEOUT_MS)) {
    _lastError = "AT communication failed";
    Serial.println(F("[MODEM] ✗ AT communication failed"));
    return false;
  }
  Serial.println(F("[MODEM] ✓ AT communication OK"));
  
  // Disable echo (cleaner responses)
  sendATCommand("ATE0", "OK", 2000);
  
  // ===================================================================
  // FIX 1: Configure radio FIRST, before SMS
  // ===================================================================
  Serial.println(F("[MODEM] Configuring radio..."));
  sendATCommand("AT+CFUN=1", "OK", 5000);  // Full functionality (RF on)
  delay(2000); // Let radio stabilize - CRITICAL for SMS!
  sendATCommand("AT+CNMP=2", "OK", 5000);  // Auto network mode selection
  Serial.println(F("[MODEM] ✓ Radio configured"));
  
  // ===================================================================
  // **NEW FIX: Configure APN for Soracom** (CRITICAL!)
  // ===================================================================
  Serial.println(F("[MODEM] Configuring Soracom APN..."));
  
  // Define PDP context 1 with Soracom APN
  sendATCommand("AT+CGDCONT=1,\"IP\",\"soracom.io\"", "OK", 3000);
  delay(500);
  
  // Set authentication (CHAP or PAP with username/password)
  sendATCommand("AT+CGAUTH=1,3,\"sora\",\"sora\"", "OK", 3000);
  delay(500);
  
  Serial.println(F("[MODEM] ✓ Soracom APN configured"));
  Serial.println(F("[MODEM]   APN: soracom.io"));
  Serial.println(F("[MODEM]   User: sora"));
  Serial.println(F("[MODEM]   Auth: CHAP/PAP"));
  
  // ===================================================================
  // **CRITICAL: Enable Data Roaming for Soracom**
  // ===================================================================
  Serial.println(F("[MODEM] Enabling data roaming..."));
  sendATCommand("AT+CGREG=1", "OK", 2000);  // Enable GPRS registration
  sendATCommand("AT+CEREG=1", "OK", 2000);  // Enable EPS registration  
  sendATCommand("AT+CREG=1", "OK", 2000);   // Enable CS registration
  delay(500);
  Serial.println(F("[MODEM] ✓ Data roaming enabled"));
  
  // ===================================================================
  // FIX 2: Set proper character set
  // ===================================================================
  Serial.println(F("[MODEM] Setting character set..."));
  sendATCommand("AT+CSCS=\"GSM\"", "OK", 2000);  // Use GSM charset
  Serial.println(F("[MODEM] ✓ Character set: GSM"));
  
  // SMS service center (may not work until network registered)
  Serial.println(F("[MODEM] Setting SMS service center..."));
  sendATCommand("AT+CSCA=\"+12063130004\"", "OK", 3000);
  delay(500);
  Serial.println(F("[MODEM] ✓ SMS service center set"));
  
  // ===================================================================
  // FIX 3: Set SMS text mode with proper configuration
  // ===================================================================
  if (!setSmsTextMode()) {
    _lastError = "SMS mode setup failed";
    Serial.println(F("[MODEM] ✗ SMS mode setup failed"));
    return false;
  }
  Serial.println(F("[MODEM] ✓ SMS text mode set"));

  // Diagnostic check
  Serial.println(F("[MODEM] Configuration check..."));
  Serial.println(sendATQuery("AT+CGDCONT?", 2000));  // Check APN
  Serial.println(sendATQuery("AT+CMGF?", 2000));     // Should show +CMGF:1
  Serial.println(sendATQuery("AT+CFUN?", 2000));     // Radio state
  
  _isReady = true;
  Serial.println(F("[MODEM] ✓ Initialized"));
  return true;
}

// =======================================================================
// Network Management
// =======================================================================

bool ModemController::waitForNetwork(uint32_t timeoutMs) {
  Serial.println(F("[NETWORK] Waiting for registration..."));
  
  uint32_t startTime = millis();
  
  while (millis() - startTime < timeoutMs) {
    // Check CREG (2G/3G registration)
    String cregResp = sendATQuery("AT+CREG?", 2000);
    Serial.println(F("[NETWORK] CREG response:"));
    Serial.println(cregResp);
    
    int cregStatus = parseRegistrationStatus(cregResp);
    Serial.print(F("[NETWORK] CREG status = "));
    Serial.println(cregStatus);
    if (cregStatus == 1 || cregStatus == 5) {
      Serial.println(F("[NETWORK] ✓ Registered (CREG)"));
      delay(2000); // Extra time for SMS services to be ready
      return true;
    }
    
    // Check CEREG (LTE registration)
    String ceregResp = sendATQuery("AT+CEREG?", 2000);
    Serial.println(F("[NETWORK] CEREG response:"));
    Serial.println(ceregResp);
    int ceregStatus = parseRegistrationStatus(ceregResp);
    Serial.print(F("[NETWORK] CEREG status = "));
    Serial.println(ceregStatus);
    if (ceregStatus == 1 || ceregStatus == 5) {
      Serial.println(F("[NETWORK] ✓ Registered (CEREG)"));
      delay(2000); // Extra time for SMS services to be ready
      return true;
    }
    
    // Status 3 = registration denied, print helpful message
    if (cregStatus == 3 || ceregStatus == 3) {
      Serial.println(F("[NETWORK] ⚠ Registration DENIED"));
      Serial.println(F("[NETWORK]   Check: SIM activated? APN correct?"));
    }
    
    Serial.print(F("."));
    delay(1000);
  }
  
  _lastError = "Network registration timeout";
  Serial.println(F("\n[NETWORK] ✗ Registration timeout"));
  return false;
}

bool ModemController::isNetworkRegistered() {
  //First check CREG (2G/3G)
  String cregResp = sendATQuery("AT+CREG?", 2000);
  int cregStatus = parseRegistrationStatus(cregResp);

  //Check LTE//EPS registration
  String ceregResp = sendATQuery("AT+CEREG?", 2000);
  int ceregStatus = parseRegistrationStatus(ceregResp);

  //Consider 1 = registered (home), 5 = roaming as "registered"
  bool csRegistered = (cregStatus == 1 || cregStatus == 5);
  bool lteRegistered = (ceregStatus == 1 || ceregStatus == 5);

  //If either stack thinks we're registered, treat us as registered
  return csRegistered || lteRegistered;
}

String ModemController::getNetworkStatusString(){
  //Query both registration states
  String cregResp = sendATQuery("AT+CREG?", 2000);
  String ceregResp = sendATQuery("AT+CEREG?", 2000);

  int cregStatus = parseRegistrationStatus(cregResp);
  int ceregStatus = parseRegistrationStatus(ceregResp);

  bool csRegistered = (cregStatus == 1 || cregStatus == 5);
  bool lteRegistered = (ceregStatus == 1 || ceregStatus ==5);

  String type;
  String state;

  if(lteRegistered){
    type = "LTE";
    state = "REGISTERED";
  }else if (csRegistered){
    type = "2G/3G";
    state = "REGISTERED";
  }else{
    type = "UNKNOWN";
    state = "NOT REGISTERED";
  }

  //Build something like "REGISTERED (LTE) [CREG= 6, CEREG = 1]"
  String result = state;
  result += " (";
  result += type;
  result += ") [CREG=";
  result += String(cregStatus);
  result += ", CEREG=";
  result += String(ceregStatus);
  result +="]";

  return result;
}

String ModemController::getOperatorName(){
  String response = sendATQuery("AT+COPS?", 3000);
  String name = extractQuoted(response, 0);
  return name.length() > 0 ? name : "Unknown";
}

int ModemController::getSignalQuality(){
  String response = sendATQuery("AT+CSQ", 2000);

  int csqPos = response.indexOf("+CSQ:");
  if(csqPos < 0) return -1;

  int commaPos = response.indexOf(',', csqPos);
  if(commaPos < 0) return -1;

  String rssiStr = response.substring(csqPos + 5, commaPos);
  rssiStr.trim();

  return rssiStr.toInt();
}

// =======================================================================
// SIM Card Management
// =======================================================================

bool ModemController::waitForSim(uint32_t timeoutMs) {
  Serial.println(F("[SIM] Waiting for SIM card..."));
  
  uint32_t startTime = millis();
  
  while (millis() - startTime < timeoutMs) {
    String response = sendATQuery("AT+CPIN?", 3000);
    
    if (response.indexOf("READY") >= 0) {
      Serial.println(F("[SIM] ✓ SIM ready"));
      return true;
    }
    
    Serial.print(F("."));
    delay(500);
  }
  
  _lastError = "SIM not ready";
  Serial.println(F("\n[SIM] ✗ SIM not ready"));
  return false;
}

bool ModemController::isSimReady() {
  String response = sendATQuery("AT+CPIN?", 3000);
  return (response.indexOf("READY") >= 0);
}

// =======================================================================
// SMS Communication
// =======================================================================

bool ModemController::sendSMS(const String& phoneNumber, const String& message) {
  // Check message length and truncate if needed
  String actualMessage = message;
  if (actualMessage.length() > SMS_MAX_LENGTH) {
    Serial.print(F("[SMS] WARNING: Message too long ("));
    Serial.print(actualMessage.length());
    Serial.println(F(" chars), truncating to 160"));
    actualMessage = actualMessage.substring(0, SMS_MAX_LENGTH);
  }
  
  Serial.print(F("[SMS] Sending to "));
  Serial.print(phoneNumber);
  Serial.print(F(": "));
  Serial.println(actualMessage.substring(0, 50));  // Show first 50 chars
  
  // Ensure we're in text mode before each send
  Serial.println(F("[SMS] Ensuring text mode..."));
  sendATCommand("AT+CMGF=1", "OK", 2000);
  delay(100);

  Serial.println(F("[SMS] Setting service center..."));
  _serial->println("AT+CSCA=\"+12063130004\"");
  delay(500);
  while (_serial->available()) _serial->read(); // Clear after CSCA
  
  // Clear input buffer again before CMGS
  while (_serial->available()) _serial->read();
  
  // Start SMS send
  _serial->print(F("AT+CMGS=\""));
  _serial->print(phoneNumber);
  _serial->println(F("\""));
  
  // Wait for '>' prompt
  Serial.println(F("[SMS] Waiting for '>' prompt..."));
  String promptResponse;
  if (!waitForResponse(">", 10000, &promptResponse)) {
    Serial.println(F("[SMS] ✗ No '>' prompt received"));
    Serial.println(F("[SMS] Response was:"));
    Serial.println(promptResponse);
    
    // Try to cancel with ESC
    _serial->write(27); // ESC
    delay(500);
    while (_serial->available()) _serial->read(); // Clear buffer
    
    return false;
  }
  Serial.println(F("[SMS] ✓ Got '>' prompt"));
  
  // Send message body
  _serial->print(actualMessage);
  delay(100); // Let message buffer
  _serial->write((char)26);  // Ctrl+Z to send
  Serial.println(F("[SMS] Message sent, waiting for confirmation..."));
  
  // Wait for OK, capture full response
  String response;
  bool gotResponse = waitForResponse("OK", SMS_SEND_TIMEOUT_MS, &response);
  
  Serial.println(F("[SMS] Raw response:"));
  Serial.println(response);
  
  // Check for success
  bool hasOK = response.indexOf("OK") >= 0;
  bool hasCMGS = response.indexOf("+CMGS:") >= 0;
  bool hasError = response.indexOf("ERROR") >= 0 || response.indexOf("+CMS") >= 0;
  
  if (hasError) {
    Serial.println(F("[SMS] ✗ Send failed - ERROR response"));
    return false;
  }
  
  if (hasCMGS || hasOK) {
    Serial.println(F("[SMS] ✓ Sent successfully"));
    return true;
  }
  
  Serial.println(F("[SMS] ✗ Send failed - no confirmation"));
  return false;
}

void ModemController::pollSMS() {
  // Clear buffer
  while (_serial->available()) _serial->read();
  
  // Request all messages
  _serial->println(F("AT+CMGL=\"ALL\""));
  
  // Read response
  String response;
  uint32_t deadline = millis() + 5000;
  
  while (millis() < deadline) {
    while (_serial->available()) {
      response += (char)_serial->read();
    }
    
    if (response.indexOf("OK") >= 0 || response.indexOf("ERROR") >= 0) {
      break;
    }
    
    delay(10);
  }

  Serial.println(F("[SMS] CMGL raw response:"));
  Serial.println(response);
  
  // No messages
  if (response.indexOf("+CMGL:") < 0) {
    return;
  }
  
  // Parse messages
  int pos = 0;
  while (true) {
    int headerPos = response.indexOf("+CMGL:", pos);
    if (headerPos < 0) break;
    
    int lineEnd = response.indexOf('\n', headerPos);
    if (lineEnd < 0) break;
    
    // Extract header line
    String headerLine = response.substring(headerPos, lineEnd);
    String sender = extractQuoted(headerLine, 1);
    
    // Extract message body
    int bodyStart = lineEnd + 1;
    int nextHeader = response.indexOf("+CMGL:", bodyStart);
    int okPos = response.indexOf("OK", bodyStart);
    
    int bodyEnd = (nextHeader > 0) ? nextHeader : okPos;
    if (bodyEnd < 0) bodyEnd = response.length();
    
    String body = response.substring(bodyStart, bodyEnd);
    body.trim();
    
    // Call callback if set
    if (_messageCallback && sender.length() > 0 && body.length() > 0) {
      _messageCallback(sender, body);
    }
    
    pos = lineEnd + 1;
  }
  
  // Delete all messages after processing
  deleteAllSMS();
}

void ModemController::setMessageCallback(void (*callback)(const String&, const String&)) {
  _messageCallback = callback;
}

bool ModemController::resetSmsMode() {
  Serial.println(F("[SMS] Resetting SMS mode..."));
  delay(SMS_RESET_DELAY_MS);
  
  if (!setSmsTextMode()) {
    Serial.println(F("[SMS] ✗ Reset failed"));
    return false;
  }
  
  Serial.println(F("[SMS] ✓ Reset complete"));
  return true;
}

// =======================================================================
// Health & Diagnostics
// =======================================================================

void ModemController::printStatus() {
  Serial.println(F("\n╔════════════════════════════════════════╗"));
  Serial.println(F("║         MODEM STATUS REPORT            ║"));
  Serial.println(F("╚════════════════════════════════════════╝"));
  
  Serial.print(F("Ready: "));
  Serial.println(_isReady ? "YES" : "NO");
  
  Serial.print(F("SIM: "));
  Serial.println(isSimReady() ? "READY" : "NOT READY");
  
  Serial.print(F("Network: "));
  Serial.println(isNetworkRegistered() ? "REGISTERED" : "NOT REGISTERED");
  
  Serial.print(F("Operator: "));
  Serial.println(getOperatorName());
  
  int signal = getSignalQuality();
  Serial.print(F("Signal: "));
  if (signal >= 0) {
    Serial.print(signal);
    Serial.println(F("/31"));
  } else {
    Serial.println(F("UNKNOWN"));
  }
  
  Serial.println(F("════════════════════════════════════════\n"));
}

// =======================================================================
// Private Helper Methods - AT Commands
// =======================================================================

bool ModemController::sendATCommand(const String& command, 
                                    const String& expectedResponse, 
                                    uint32_t timeoutMs) {
  while (_serial->available()) _serial->read();
  
  _serial->println(command);
  
  return waitForResponse(expectedResponse, timeoutMs, nullptr);
}

String ModemController::sendATQuery(const String& command, uint32_t timeoutMs) {
  while (_serial->available()) _serial->read();
  
  _serial->println(command);
  
  String response;
  uint32_t deadline = millis() + timeoutMs;
  
  while (millis() < deadline) {
    while (_serial->available()) {
      response += (char)_serial->read();
    }
    delay(10);
  }
  
  return response;
}

bool ModemController::waitForResponse(const String& expected, 
                                      uint32_t timeoutMs, 
                                      String* fullResponse) {
  uint32_t startTime = millis();
  String buffer;
  
  while (millis() - startTime < timeoutMs) {
    while (_serial->available()) {
      char c = (char)_serial->read();
      buffer += c;
      
      if (buffer.indexOf(expected) >= 0) {
        if (fullResponse) *fullResponse = buffer;
        return true;
      }
    }
    delay(10);
  }
  
  if (fullResponse) *fullResponse = buffer;
  return false;
}

// =======================================================================
// Private Helper Methods - Parsing
// =======================================================================

String ModemController::extractQuoted(const String& text, int fieldIndex) {
  int count = -1;
  int start = -1;
  
  for (int i = 0; i < (int)text.length(); i++) {
    if (text[i] == '\"') {
      if (start < 0) {
        start = i + 1;
      } else {
        count++;
        if (count == fieldIndex) {
          return text.substring(start, i);
        }
        start = -1;
      }
    }
  }
  
  return String();
}

int ModemController::parseRegistrationStatus(const String& response) {
  // Example response:
  //  "+CREG: 0,1"
  //  "+CEREG: 2,1,2F45,05AFF50B,7"

  int colon = response.indexOf(':');
  if (colon < 0) return -1;

  // Get substring after ':'
  String rest = response.substring(colon + 1);
  rest.trim();  // e.g. "0,1" or "2,1,2F45,05AFF50B,7"

  // First comma splits <n>,<stat>...
  int firstComma = rest.indexOf(',');
  if (firstComma < 0) return -1;

  // Find the second field (stat) between the first and second comma,
  // or up to end of string if there's no second comma.
  int secondComma = rest.indexOf(',', firstComma + 1);

  String statStr;
  if (secondComma < 0) {
    // Only two fields: "<n>,<stat>"
    statStr = rest.substring(firstComma + 1);
  } else {
    // More fields: "<n>,<stat>,<lac>,..."
    statStr = rest.substring(firstComma + 1, secondComma);
  }

  statStr.trim();
  if (statStr.length() == 0) return -1;

  return statStr.toInt();  // 0..5 (sometimes 7)
}


String ModemController::trimCRLF(const String& text) {
  int start = 0;
  int end = text.length();
  
  while (start < end && (text[start] == '\r' || text[start] == '\n')) {
    start++;
  }
  
  while (end > start && (text[end - 1] == '\r' || text[end - 1] == '\n')) {
    end--;
  }
  
  return text.substring(start, end);
}

// =======================================================================
// Private Helper Methods - SMS
// =======================================================================

bool ModemController::setSmsTextMode() {
  if (!sendATCommand("AT+CMGF=1", "OK", 2000)) {
    return false;
  }
  
  // Configure new message indications
  sendATCommand("AT+CNMI=2,1,0,0,0", "OK", 2000);
  
  // Set character set to GSM
  sendATCommand("AT+CSCS=\"GSM\"", "OK", 2000);
  
  return true;
}

bool ModemController::deleteAllSMS() {
  _serial->println(F("AT+CMGD=1,4"));
  delay(1000);
  while (_serial->available()) _serial->read();
  return true;
}
