#include "PrayerConfigStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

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

  String json;
  serializeJson(doc, json);
  return Storage.writeFile(PRAYER_FILE_JSON, json);
}

bool PrayerConfigStore::loadFromFile() {
  if (Storage.exists(PRAYER_FILE_JSON)) {
    String json = Storage.readFile(PRAYER_FILE_JSON);
    if (!json.isEmpty()) {
      JsonDocument doc;
      auto error = deserializeJson(doc, json.c_str());
      if (error) {
        // Keep the in-memory defaults; don't overwrite the file, it may be a
        // hand-edit gone wrong that the user wants to fix on the SD card.
        LOG_ERR("PRAYER", "Config parse error: %s, using defaults", error.c_str());
        return false;
      }

      latitude = doc["latitude"] | latitude;
      longitude = doc["longitude"] | longitude;
      method = doc["method"] | method;
      timezone = doc["timezone"] | timezone;
      LOG_DBG("PRAYER", "Config loaded: lat=%.2f lon=%.2f method=%u tz=%s", latitude, longitude, method,
              timezone.c_str());
      return true;
    }
  }

  // No config yet: write the defaults once so the file can be edited on the SD card.
  LOG_DBG("PRAYER", "No config file, writing defaults");
  return saveToFile();
}
