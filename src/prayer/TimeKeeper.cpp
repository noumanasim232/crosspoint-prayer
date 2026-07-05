#include "TimeKeeper.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_sntp.h>

#include <cstdlib>

#include "PrayerConfigStore.h"

// Initialize the static instance
TimeKeeper TimeKeeper::instance;

namespace {
constexpr char TIME_MARKER_FILE[] = "/.crosspoint/prayer_time.json";

// Reject epochs outside a plausible window (before this project existed, or
// past 2100) so a corrupt marker can't set the clock to nonsense.
constexpr time_t MIN_VALID_EPOCH = 1735689600;  // 2025-01-01 00:00:00 UTC
constexpr time_t MAX_VALID_EPOCH = 4102444800;  // 2100-01-01 00:00:00 UTC
}  // namespace

void TimeKeeper::applyTimezone() const {
  // Standard ESP32 TZ environment approach: localtime() then applies the
  // POSIX rules (including DST transitions) automatically.
  setenv("TZ", PRAYER_CONFIG.getTimezone(), 1);
  tzset();
}

bool TimeKeeper::syncFromNtp() {
  if (WiFi.status() != WL_CONNECTED) {
    LOG_ERR("PRAYER", "NTP sync skipped: WiFi not connected");
    return false;
  }

  applyTimezone();

  // Stop SNTP if already running (can't reconfigure while running)
  if (esp_sntp_enabled()) {
    esp_sntp_stop();
  }

  esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
  esp_sntp_setservername(0, "pool.ntp.org");
  esp_sntp_setservername(1, "time.google.com");
  esp_sntp_init();

  // Wait for time to sync (with timeout). This is our one shot at trusted
  // time this boot, so allow a little longer than the usual 5s.
  bool synced = false;
  const int maxRetries = 100;  // 10 seconds max
  for (int retry = 0; retry < maxRetries; retry++) {
    if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
      synced = true;
      break;
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
  if (!synced) {
    // A response can land during the last delay tick; look once more before
    // declaring failure so a completed sync is never thrown away.
    synced = sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
  }

  const time_t now = time(nullptr);
  if (!synced || now < MIN_VALID_EPOCH || now > MAX_VALID_EPOCH) {
    // Stop SNTP so a late response can't step the clock behind our back after
    // the caller has fallen back to the stale marker.
    esp_sntp_stop();
    LOG_ERR("PRAYER", "NTP sync failed (no response within 10s or implausible time)");
    return false;
  }

  clockSet = true;
  trusted = true;

  tm local = {};
  localtime_r(&now, &local);
  LOG_INF("PRAYER", "NTP synced: %04d-%02d-%02d %02d:%02d local time", local.tm_year + 1900, local.tm_mon + 1,
          local.tm_mday, local.tm_hour, local.tm_min);

  persistMarker();
  return true;
}

bool TimeKeeper::restoreFromMarker() {
  if (!Storage.exists(TIME_MARKER_FILE)) {
    LOG_INF("PRAYER", "No last-known-time marker on SD");
    return false;
  }

  String json = Storage.readFile(TIME_MARKER_FILE);
  if (json.isEmpty()) {
    LOG_ERR("PRAYER", "Time marker unreadable");
    return false;
  }

  JsonDocument doc;
  auto error = deserializeJson(doc, json.c_str());
  if (error) {
    LOG_ERR("PRAYER", "Time marker parse error: %s", error.c_str());
    return false;
  }

  const long long epoch = doc["epoch"] | 0LL;
  if (epoch < MIN_VALID_EPOCH || epoch > MAX_VALID_EPOCH) {
    LOG_ERR("PRAYER", "Time marker epoch out of range, ignoring");
    return false;
  }

  applyTimezone();
  timeval tv = {};
  tv.tv_sec = static_cast<time_t>(epoch);
  settimeofday(&tv, nullptr);

  clockSet = true;
  trusted = false;  // marker time is never trusted, even if NTP synced earlier this boot
  markerEpoch = static_cast<time_t>(epoch);

  tm local = {};
  localtime_r(&markerEpoch, &local);
  LOG_INF("PRAYER", "Clock restored from marker: %04d-%02d-%02d %02d:%02d local - STALE, do not trust",
          local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min);
  return true;
}

bool TimeKeeper::persistMarker() const {
  if (!clockSet) {
    LOG_DBG("PRAYER", "Marker not persisted: clock never set this boot");
    return false;
  }

  Storage.mkdir("/.crosspoint");

  JsonDocument doc;
  doc["epoch"] = static_cast<long long>(time(nullptr));

  String json;
  serializeJson(doc, json);
  if (!Storage.writeFile(TIME_MARKER_FILE, json)) {
    LOG_ERR("PRAYER", "Failed to write time marker");
    return false;
  }
  LOG_DBG("PRAYER", "Time marker persisted");
  return true;
}

bool TimeKeeper::currentLocalTime(tm& out) const {
  if (!clockSet) {
    return false;
  }
  const time_t now = time(nullptr);
  localtime_r(&now, &out);
  return true;
}
