// location.h - Location Data Structure
// =======================================================================
// Defines the LocationFix structure for storing location data from
// various sources (WiFi, Cell Tower, GPS) with accuracy and timestamp
// =======================================================================

#ifndef LOCATION_H
#define LOCATION_H

#include <Arduino.h>

// =======================================================================
// LocationFix - Universal Location Data Structure
// =======================================================================
// Stores location data from any source (WiFi/Cell/GPS) with metadata
// about accuracy, timestamp, and source type for intelligent selection
// =======================================================================

struct LocationFix {
  // Geographic Coordinates
  float latitude;           // Degrees, -90 to +90
  float longitude;          // Degrees, -180 to +180
  
  // Quality Metrics
  float accuracy;           // Estimated accuracy in meters
  unsigned long timestamp;  // When acquired (millis())
  
  // Metadata
  String source;            // "WIFI", "CELL", "GPS", or "NONE"
  bool isValid;            // Is this a valid location?
  
  // =======================================================================
  // Constructors
  // =======================================================================
  
  // Default constructor - creates invalid location
  LocationFix() 
    : latitude(0.0f)
    , longitude(0.0f)
    , accuracy(9999.0f)
    , timestamp(0)
    , source("NONE")
    , isValid(false)
  {
  }
  
  // Constructor with data - creates valid location
  LocationFix(float lat, float lon, float acc, const String& src)
    : latitude(lat)
    , longitude(lon)
    , accuracy(acc)
    , timestamp(millis())
    , source(src)
    , isValid(true)
  {
  }
  
  // =======================================================================
  // Quality Assessment
  // =======================================================================
  
  // Get quality rating as string
  String getQualityRating() const {
    if (!isValid) return "INVALID";
    if (accuracy < 50) return "EXCELLENT";
    if (accuracy < 200) return "GOOD";
    if (accuracy < 1000) return "FAIR";
    return "POOR";
  }
  
  // Get age in seconds
  unsigned long getAgeSeconds() const {
    if (!isValid || timestamp == 0) return 0;
    return (millis() - timestamp) / 1000;
  }
  
  // Check if location is stale (older than threshold)
  bool isStale(unsigned long maxAgeMs = 600000) const {  // 10 minutes default
    if (!isValid) return true;
    return (millis() - timestamp) > maxAgeMs;
  }
  
  // =======================================================================
  // Source Ranking (for selecting best location)
  // =======================================================================
  // GPS > WiFi > Cell in terms of accuracy potential
  // =======================================================================
  
  int getSourceRank() const {
    if (source == "GPS") return 0;      // Best
    if (source == "WIFI") return 1;     // Good
    if (source == "CELL") return 2;     // Fallback
    return 3;                           // Unknown
  }
  
  // =======================================================================
  // Comparison: Is this location better than another?
  // =======================================================================
  // Considers: accuracy, source quality, freshness
  // =======================================================================
  
  bool isBetterThan(const LocationFix& other) const {
    // Invalid locations are never better
    if (!isValid) return false;
    if (!other.isValid) return true;
    
    // If accuracy differs significantly (>20%), prefer more accurate
    if (accuracy < other.accuracy * 0.8f) return true;   // This is 20%+ better
    if (other.accuracy < accuracy * 0.8f) return false;  // Other is 20%+ better
    
    // If accuracy is similar, prefer better source
    int thisRank = getSourceRank();
    int otherRank = other.getSourceRank();
    if (thisRank < otherRank) return true;
    if (otherRank < thisRank) return false;
    
    // If same source and similar accuracy, prefer newer
    return timestamp > other.timestamp;
  }
  
  // =======================================================================
  // Formatting for SMS
  // =======================================================================
  // Creates user-friendly SMS message with location data and map link
  // =======================================================================
  
  String toSmsString() const {
    if (!isValid) {
      return "NO LOCATION YET";
    }
    
    // Calculate age
    unsigned long ageSec = getAgeSeconds();
    
    // Format: Source, coordinates, accuracy, age, quality
    char buffer[200];
    snprintf(buffer, sizeof(buffer),
             "%s LOC:\nLat=%.6f\nLon=%.6f\nAcc=%.0fm\nAge=%lus\n%s",
             source.c_str(),
             latitude,
             longitude,
             accuracy,
             ageSec,
             getQualityRating().c_str());
    
    String result = String(buffer);
    
    // Add Google Maps link
    char linkBuffer[100];
    snprintf(linkBuffer, sizeof(linkBuffer),
             "\nhttps://maps.google.com/?q=%.6f,%.6f",
             latitude,
             longitude);
    result += String(linkBuffer);
    
    return result;
  }
  
  // =======================================================================
  // Debug Output
  // =======================================================================
  
  void printDebug() const {
    Serial.println(F("=== LocationFix ==="));
    Serial.print(F("  Valid: ")); Serial.println(isValid ? "YES" : "NO");
    if (isValid) {
      Serial.print(F("  Source: ")); Serial.println(source);
      Serial.print(F("  Latitude: ")); Serial.println(latitude, 6);
      Serial.print(F("  Longitude: ")); Serial.println(longitude, 6);
      Serial.print(F("  Accuracy: ")); Serial.print(accuracy); Serial.println(F("m"));
      Serial.print(F("  Age: ")); Serial.print(getAgeSeconds()); Serial.println(F("s"));
      Serial.print(F("  Quality: ")); Serial.println(getQualityRating());
    }
    Serial.println(F("=================="));
  }
};

#endif // LOCATION_H