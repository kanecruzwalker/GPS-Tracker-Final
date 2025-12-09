// modem.h - SIM7670G Modem Control & SMS Communication
// =======================================================================
// Handles all modem operations including:
// - Power control and initialization
// - AT command communication
// - SMS sending and receiving
// - Network registration
// - Signal quality monitoring
// =======================================================================

#ifndef MODEM_H
#define MODEM_H

#include <Arduino.h>
#include "config.h"

// =======================================================================
// ModemController Class
// =======================================================================
// Manages the SIM7670G modem for cellular communication and SMS
// =======================================================================

class ModemController {
public:
  // Constructor
  ModemController(HardwareSerial& serial);
  
  // =======================================================================
  // Initialization & Power Management
  // =======================================================================
  
  // Power on the modem (performs boot sequence)
  bool powerOn();
  
  // Initialize modem (AT commands, SMS mode)
  bool initialize();
  
  // Check if modem is ready
  bool isReady() const { return _isReady; }
  
  // =======================================================================
  // Network Management
  // =======================================================================
  
  // Wait for network registration (blocks until registered or timeout)
  bool waitForNetwork(uint32_t timeoutMs = MODEM_NETWORK_TIMEOUT_MS);
  
  // Check if registered to network
  bool isNetworkRegistered();

  //Get a human-readable summary of network type and registration status
  //Example: "REGISTERED (LTE) [CREG=6, CEREG=1]"
  String getNetworkStatusString();
  
  // Get operator name (e.g., "T-Mobile")
  String getOperatorName();
  
  // Get signal quality (0-31, or -1 on error)
  int getSignalQuality();
  
  // =======================================================================
  // SIM Card Management
  // =======================================================================
  
  // Wait for SIM card to be ready
  bool waitForSim(uint32_t timeoutMs = SIM_READY_TIMEOUT_MS);
  
  // Check if SIM is ready
  bool isSimReady();
  
  // =======================================================================
  // SMS Communication
  // =======================================================================
  
  // Send SMS message
  // Returns: true if sent successfully
  bool sendSMS(const String& phoneNumber, const String& message);
  
  // Check for incoming SMS and process them
  // Calls messageCallback for each message found
  void pollSMS();
  
  // Set callback for incoming messages
  // Callback signature: void callback(String sender, String body)
  void setMessageCallback(void (*callback)(const String&, const String&));
  
  // Ensure SMS text mode is set (call after WiFi operations)
  bool resetSmsMode();
  
  // =======================================================================
  // Health & Diagnostics
  // =======================================================================
  
  // Print modem status to Serial
  void printStatus();
  
  // Get last error message
  String getLastError() const { return _lastError; }

private:
  // =======================================================================
  // Private Members
  // =======================================================================
  
  HardwareSerial* _serial;              // UART connection to modem
  bool _isReady;                        // Is modem initialized?
  String _lastError;                    // Last error message
  void (*_messageCallback)(const String&, const String&);  // SMS callback
  
  // =======================================================================
  // Private Helper Methods - AT Commands
  // =======================================================================
  
  // Send AT command and wait for expected response
  bool sendATCommand(const String& command, 
                     const String& expectedResponse, 
                     uint32_t timeoutMs = 2000);
  
  // Send AT command and capture full response
  String sendATQuery(const String& command, uint32_t timeoutMs = 2000);
  
  // Wait for specific string in serial buffer
  bool waitForResponse(const String& expected, 
                       uint32_t timeoutMs, 
                       String* fullResponse = nullptr);
  
  // =======================================================================
  // Private Helper Methods - Parsing
  // =======================================================================
  
  // Extract text between quotes (for parsing AT responses)
  String extractQuoted(const String& text, int fieldIndex);
  
  // Parse registration status from AT+CREG or AT+CEREG response
  int parseRegistrationStatus(const String& response);
  
  // Trim CR/LF from string
  String trimCRLF(const String& text);
  
  // =======================================================================
  // Private Helper Methods - SMS
  // =======================================================================
  
  // Set SMS text mode (required for text SMS)
  bool setSmsTextMode();
  
  // Delete all SMS messages
  bool deleteAllSMS();
};

#endif // MODEM_H