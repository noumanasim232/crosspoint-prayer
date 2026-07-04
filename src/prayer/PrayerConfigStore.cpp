#include "PrayerConfigStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <cstdio>

// Initialize the static instance
PrayerConfigStore PrayerConfigStore::instance;

namespace {
constexpr char PRAYER_FILE_JSON[] = "/.crosspoint/prayer.json";
}  // namespace

bool PrayerConfigStore::saveToFile() const {
  Storage.mkdir("/.crosspoint");

  JsonDocument doc;
  doc["latitude"] = latitude;
  doc["longitude"] = longitude;
  doc["method"] = method;
  doc["timezone"] = timezone;
  doc["apiTimezone"] = apiTimezone;

  String json;
  serializeJson(doc, json);
  return Storage.writeFile(PRAYER_FILE_JSON, json);
}

bool PrayerConfigStore::loadFromFile() {
  if (!Storage.exists(PRAYER_FILE_JSON)) {
    // First run: write the defaults once so the file can be edited on the SD card.
    LOG_DBG("PRAYER", "No config file, writing defaults");
    return saveToFile();
  }

  String json = Storage.readFile(PRAYER_FILE_JSON);
  if (json.isEmpty()) {
    // The file is there but could not be read; keep the defaults in RAM and
    // leave the file alone rather than clobbering whatever the user put there.
    LOG_ERR("PRAYER", "Config file exists but is unreadable, using defaults");
    return false;
  }

  JsonDocument doc;
  auto error = deserializeJson(doc, json.c_str());
  if (error) {
    // Same rule: it may be a hand-edit gone wrong the user wants to fix.
    LOG_ERR("PRAYER", "Config parse error: %s, using defaults", error.c_str());
    return false;
  }

  latitude = doc["latitude"] | latitude;
  longitude = doc["longitude"] | longitude;
  method = doc["method"] | method;
  if (const char* tz = doc["timezone"] | static_cast<const char*>(nullptr)) {
    snprintf(timezone, sizeof(timezone), "%s", tz);
  }
  if (const char* tz = doc["apiTimezone"] | static_cast<const char*>(nullptr)) {
    snprintf(apiTimezone, sizeof(apiTimezone), "%s", tz);
  }
  LOG_DBG("PRAYER", "Config loaded: lat=%.2f lon=%.2f method=%u tz=%s api-tz=%s", latitude, longitude, method, timezone,
          apiTimezone);
  return true;
}
