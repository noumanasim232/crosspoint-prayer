#pragma once
#include <cstdint>
#include <string>

/**
 * Singleton class for storing the prayer feature configuration on the SD card
 * (/.crosspoint/prayer.json).
 *
 * Reads fall back to the defaults below field by field, so a missing file or a
 * partially edited one always yields a usable config. When no file exists, the
 * defaults are written out once so the config can be edited on the SD card.
 */
class PrayerConfigStore {
 private:
  static PrayerConfigStore instance;

  // Defaults: Dallas, TX (city center), ISNA calculation, America/Chicago with DST rules.
  float latitude = 32.7767f;
  float longitude = -96.7970f;
  uint8_t method = 2;                               // Aladhan calculation method id (2 = ISNA)
  std::string timezone = "CST6CDT,M3.2.0,M11.1.0";  // POSIX TZ string, handles DST automatically

  // Private constructor for singleton
  PrayerConfigStore() = default;

 public:
  // Delete copy constructor and assignment
  PrayerConfigStore(const PrayerConfigStore&) = delete;
  PrayerConfigStore& operator=(const PrayerConfigStore&) = delete;

  // Get singleton instance
  static PrayerConfigStore& getInstance() { return instance; }

  // Save/load from SD card
  bool saveToFile() const;
  bool loadFromFile();

  float getLatitude() const { return latitude; }
  float getLongitude() const { return longitude; }
  uint8_t getMethod() const { return method; }
  const std::string& getTimezone() const { return timezone; }
};

// Helper macro to access the prayer config store
#define PRAYER_CONFIG PrayerConfigStore::getInstance()
