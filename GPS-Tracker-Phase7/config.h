// config.h - Hardware Configuration for LilyGO T-SIM7670G-S3 v1.1
// =======================================================================
// This file contains all hardware-specific pin definitions and constants
// for the LilyGO T-SIM7670G-S3 board with ESP32-S3 and SIM7670G modem
// =======================================================================

#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// =======================================================================
// CLOUD CONFIGURATION (NEW for Phase 2)
// =======================================================================
#define CLOUD_BASE_URL "us-central1-gps-tracker-cloud.cloudfunctions.net"
#define CLOUD_GET_COMMAND_PATH "/getCommand"
#define CLOUD_POST_LOCATION_PATH "/postLocation"
#define CLOUD_POST_STATUS_PATH "/postStatus"

// =======================================================================
// HARDWARE: LilyGO T-SIM7670G-S3 v1.1
// =======================================================================
// Board: ESP32-S3-WROOM-1
// Modem: SIM7670G (LTE Cat-1)
// Power: 2x 18650 batteries (3.7V, ~4000mAh total)
// =======================================================================

// Modem UART Configuration
#define MODEM_BAUDRATE              115200
#define MODEM_TX_PIN                11      // ESP32 TX -> Modem RX
#define MODEM_RX_PIN                10      // ESP32 RX <- Modem TX
#define SerialAT                    Serial1 // Hardware serial for modem

// Modem Control Pins
#define MODEM_PWRKEY_PIN            18      // Power key (boot sequence)
#define MODEM_RESET_PIN             17      // Hardware reset (active LOW)
#define MODEM_DTR_PIN               9       // Data Terminal Ready (sleep control)

// Status LED
#define BOARD_LED_PIN               12      // On-board LED
#define LED_ON                      LOW     // LED is active LOW

// GPS/GNSS Control
#define MODEM_GPS_ENABLE_PIN        4       // GPS power control
#define MODEM_GPS_ENABLE_LEVEL      HIGH    // HIGH = GPS on

// Battery & Solar Monitoring (ADC pins)
#define BOARD_BAT_ADC_PIN           4       // Battery voltage ADC
#define BOARD_SOLAR_ADC_PIN         5       // Solar panel voltage ADC

// SD Card Interface (SPI)
#define BOARD_MISO_PIN              47      // SPI MISO
#define BOARD_MOSI_PIN              14      // SPI MOSI
#define BOARD_SCK_PIN               21      // SPI Clock
#define BOARD_SD_CS_PIN             13      // SD Card Chip Select






// =======================================================================
// CONFIGURATION: Location Services
// =======================================================================
// Google Geolocation API
#define GOOGLE_API_KEY              "TEMP"

// Cellular Network
//#define CELLULAR_APN                "fast.t-mobile.com"  // T-Mobile APN
// #define CELLULAR_APN                "wholesale"  // Mint Mobile APN
#define CELLULAR_APN                "soracom.io"  // Soracom APN

// Location Accuracy Thresholds (meters)
#define LOCATION_EXCELLENT          50      // < 50m is excellent
#define LOCATION_GOOD               200     // < 200m is good
#define LOCATION_FAIR               1000    // < 1000m is fair
#define LOCATION_POOR               5000    // > 5000m is poor

// Location Staleness (milliseconds)
#define LOCATION_FRESH_MS           (5 * 60 * 1000)    // 5 minutes
#define LOCATION_STALE_MS           (30 * 60 * 1000)   // 30 minutes

// =======================================================================
// CONFIGURATION: SMS Commands
// =======================================================================

// SMS Polling Interval
#define SMS_POLL_INTERVAL_MS        3000    // Check for SMS every 3 seconds

// SMS Command Timeout
#define SMS_SEND_TIMEOUT_MS         60000   // 60 seconds to send SMS

// SMS Message Length Limit
#define SMS_MAX_LENGTH              160     // Standard SMS limit

// =======================================================================
// CONFIGURATION: Timing & Delays
// =======================================================================

// Modem Boot Timing
#define MODEM_BOOT_DELAY_MS         5000    // Wait 5s after power key
#define MODEM_INIT_TIMEOUT_MS       10000   // 10s to initialize AT commands
#define MODEM_NETWORK_TIMEOUT_MS    90000   // 90s to register to network

// SIM Card Timing
#define SIM_READY_TIMEOUT_MS        20000   // 20s for SIM to be ready

// Stability Delays
#define WIFI_STABILIZE_DELAY_MS     200     // Wait after WiFi mode change
#define SMS_RESET_DELAY_MS          200     // Wait before SMS mode reset

// =======================================================================
// CONFIGURATION: BLE (Phase 6)
// =======================================================================

#define BLE_DEVICE_NAME             "GPS-Tracker"
#define BLE_TIMEOUT_MS              (30 * 60 * 1000)  // 30 minutes

// =======================================================================
// CONFIGURATION: Debug & Logging
// =======================================================================

#define SERIAL_DEBUG_BAUD           115200  // Serial monitor baud rate
#define ENABLE_VERBOSE_LOGGING      true    // Enable detailed logs

// Debug macros
#if ENABLE_VERBOSE_LOGGING
  #define DEBUG_PRINT(x)            Serial.print(x)
  #define DEBUG_PRINTLN(x)          Serial.println(x)
  #define DEBUG_PRINTF(...)         Serial.printf(__VA_ARGS__)
#else
  #define DEBUG_PRINT(x)
  #define DEBUG_PRINTLN(x)
  #define DEBUG_PRINTF(...)
#endif

// =======================================================================
// STATUS: Health Check Thresholds
// =======================================================================

#define MIN_SIGNAL_QUALITY          5       // Minimum acceptable signal (0-31)
#define LOW_BATTERY_THRESHOLD       3.3     // Low battery voltage (volts)

#endif // CONFIG_H