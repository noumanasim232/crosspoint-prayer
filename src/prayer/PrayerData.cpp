#include "PrayerData.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "PrayerConfigStore.h"
#include "TimeKeeper.h"
#include "network/HttpDownloader.h"

namespace {
constexpr char CACHE_DIR[] = "/.crosspoint/prayer";
constexpr char API_BASE[] = "https://api.aladhan.com/v1/calendar";

void cachePath(int year, int month, char* buf, size_t bufSize) {
  snprintf(buf, bufSize, "%s/cache_%04d_%02d.json", CACHE_DIR, year, month);
}

// Stream-parse one day out of the cached month file. The filter keeps only
// the six timings, the Hijri and Gregorian date fields, and the query meta,
// so the ~40KB raw JSON is consumed byte by byte off the SD card and never
// sits in RAM whole.
bool parseDayFromFile(const char* path, int year, int month, int day, PrayerDay& out) {
  HalFile file;
  if (!Storage.openFileForRead("PRAYER", path, file)) {
    LOG_ERR("PRAYER", "Cannot open cache %s", path);
    return false;
  }

  JsonDocument filter;
  filter["code"] = true;
  JsonObject dayFilter = filter["data"][0].to<JsonObject>();
  for (uint8_t i = 0; i < PrayerDay::TIMING_COUNT; i++) {
    dayFilter["timings"][PrayerData::timingName(i)] = true;
  }
  dayFilter["date"]["gregorian"]["date"] = true;
  dayFilter["date"]["hijri"]["day"] = true;
  dayFilter["date"]["hijri"]["year"] = true;
  dayFilter["date"]["hijri"]["month"]["en"] = true;
  dayFilter["meta"]["latitude"] = true;
  dayFilter["meta"]["longitude"] = true;
  dayFilter["meta"]["method"]["id"] = true;
  dayFilter["meta"]["timezone"] = true;

  const uint32_t heapBefore = ESP.getFreeHeap();
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, file, DeserializationOption::Filter(filter));
  if (err) {
    LOG_ERR("PRAYER", "Cache parse error: %s", err.c_str());
    return false;
  }
  LOG_DBG("PRAYER", "Cache parsed, filtered month costs ~%d bytes heap", (int)(heapBefore - ESP.getFreeHeap()));

  const int code = doc["code"] | 0;
  if (code != 200) {
    LOG_ERR("PRAYER", "Cache holds an API error response (code %d)", code);
    return false;
  }

  JsonArrayConst days = doc["data"].as<JsonArrayConst>();
  if (day < 1 || static_cast<size_t>(day) > days.size()) {
    LOG_ERR("PRAYER", "Day %d not in cache (%u days)", day, static_cast<unsigned>(days.size()));
    return false;
  }
  JsonObjectConst dayObj = days[day - 1];

  // data[] is ordered by day of month; verify we picked the date we meant to.
  char expected[11];
  snprintf(expected, sizeof(expected), "%02d-%02d-%04d", day, month, year);
  const char* gregorian = dayObj["date"]["gregorian"]["date"] | "";
  if (strcmp(gregorian, expected) != 0) {
    LOG_ERR("PRAYER", "Cache date mismatch: wanted %s, found %s", expected, gregorian);
    return false;
  }
  snprintf(out.gregorianDate, sizeof(out.gregorianDate), "%s", gregorian);

  // The response embeds the query it answered. If the config was edited since
  // this month was fetched, the cache answers the wrong question - report it
  // as unusable so the caller refetches instead of serving another location's
  // times until the filename rolls at the next month.
  JsonObjectConst meta = dayObj["meta"];
  const float metaLat = meta["latitude"] | 999.0f;
  const float metaLon = meta["longitude"] | 999.0f;
  const int metaMethod = meta["method"]["id"] | -1;
  const char* metaTimezone = meta["timezone"] | "";
  if (fabsf(metaLat - PRAYER_CONFIG.getLatitude()) > 0.005f || fabsf(metaLon - PRAYER_CONFIG.getLongitude()) > 0.005f ||
      metaMethod != PRAYER_CONFIG.getMethod() || strcmp(metaTimezone, PRAYER_CONFIG.getApiTimezone()) != 0) {
    LOG_INF("PRAYER", "Cache was fetched with a different location/method/timezone, treating it as stale");
    return false;
  }

  JsonObjectConst timings = dayObj["timings"];
  for (uint8_t i = 0; i < PrayerDay::TIMING_COUNT; i++) {
    const char* text = timings[PrayerData::timingName(i)] | static_cast<const char*>(nullptr);
    const int minutes = PrayerData::parseTimeToMinutes(text);
    if (minutes < 0) {
      LOG_ERR("PRAYER", "Bad %s time in cache: %s", PrayerData::timingName(i), text ? text : "(missing)");
      return false;
    }
    out.times[i] = static_cast<int16_t>(minutes);
  }

  JsonObjectConst hijri = dayObj["date"]["hijri"];
  out.hijriDay = static_cast<uint8_t>(atoi(hijri["day"] | "0"));
  out.hijriYear = static_cast<uint16_t>(atoi(hijri["year"] | "0"));
  snprintf(out.hijriMonth, sizeof(out.hijriMonth), "%s", static_cast<const char*>(hijri["month"]["en"] | ""));

  return true;
}
}  // namespace

const char* PrayerData::timingName(uint8_t timing) {
  static constexpr const char* NAMES[PrayerDay::TIMING_COUNT] = {"Fajr", "Sunrise", "Dhuhr", "Asr", "Maghrib", "Isha"};
  return timing < PrayerDay::TIMING_COUNT ? NAMES[timing] : "?";
}

int PrayerData::parseTimeToMinutes(const char* text) {
  if (!text) {
    return -1;
  }
  char* end = nullptr;
  const long hours = strtol(text, &end, 10);
  if (end == text || *end != ':') {
    return -1;
  }
  const char* minutesStart = end + 1;
  const long minutes = strtol(minutesStart, &end, 10);
  if (end == minutesStart) {
    return -1;
  }
  // Anything after the minutes, like the " (CDT)" timezone tag, is ignored.
  if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59) {
    return -1;
  }
  return static_cast<int>(hours * 60 + minutes);
}

void PrayerData::formatMinutes12h(int minutes, char* buf, size_t bufSize) {
  if (minutes < 0 || minutes >= 24 * 60) {
    snprintf(buf, bufSize, "--:--");
    return;
  }
  const int hour24 = minutes / 60;
  const int hour12 = (hour24 % 12 == 0) ? 12 : hour24 % 12;
  snprintf(buf, bufSize, "%d:%02d %s", hour12, minutes % 60, hour24 < 12 ? "AM" : "PM");
}

bool PrayerData::ensureMonthCached(int year, int month, bool allowNetwork) {
  char path[48];
  cachePath(year, month, path, sizeof(path));
  if (Storage.exists(path)) {
    LOG_DBG("PRAYER", "Cache hit: %s", path);
    return true;
  }
  if (!allowNetwork) {
    LOG_INF("PRAYER", "No cache for %04d-%02d and network use not allowed", year, month);
    return false;
  }
  return fetchMonth(year, month);
}

bool PrayerData::fetchMonth(int year, int month) {
  if (WiFi.status() != WL_CONNECTED) {
    LOG_ERR("PRAYER", "Fetch skipped: WiFi not connected");
    return false;
  }

  Storage.mkdir(CACHE_DIR);

  char url[192];
  snprintf(url, sizeof(url), "%s/%04d/%02d?latitude=%.4f&longitude=%.4f&method=%u&timezonestring=%s", API_BASE, year,
           month, PRAYER_CONFIG.getLatitude(), PRAYER_CONFIG.getLongitude(),
           static_cast<unsigned>(PRAYER_CONFIG.getMethod()), PRAYER_CONFIG.getApiTimezone());

  char path[48];
  cachePath(year, month, path, sizeof(path));
  char tmpPath[52];
  snprintf(tmpPath, sizeof(tmpPath), "%s.tmp", path);

  LOG_INF("PRAYER", "Fetching calendar %04d-%02d from Aladhan", year, month);
  const auto result = HttpDownloader::downloadToFile(url, tmpPath);
  if (result != HttpDownloader::OK) {
    // downloadToFile already removed the partial temp file.
    LOG_ERR("PRAYER", "Calendar download failed (error %d)", static_cast<int>(result));
    return false;
  }

  // Replace the old cache only once the download completed, so a failed fetch
  // can never destroy a previously good month.
  if (Storage.exists(path)) {
    Storage.remove(path);
  }
  if (!Storage.rename(tmpPath, path)) {
    LOG_ERR("PRAYER", "Failed to move calendar into %s", path);
    Storage.remove(tmpPath);
    return false;
  }
  LOG_INF("PRAYER", "Calendar cached: %s", path);

  // A successful fetch is fresh proof of progress for the clock marker
  // (spec: persist after every successful sync or fetch). No-op if the clock
  // was never set this boot.
  TIME_KEEPER.persistMarker();
  return true;
}

bool PrayerData::loadDay(int year, int month, int day, bool allowNetwork, PrayerDay& out) {
  if (!ensureMonthCached(year, month, allowNetwork)) {
    return false;
  }

  char path[48];
  cachePath(year, month, path, sizeof(path));
  if (parseDayFromFile(path, year, month, day, out)) {
    return true;
  }

  if (!allowNetwork) {
    return false;
  }

  // The cache exists but is corrupt or doesn't cover the day: refetch once.
  LOG_INF("PRAYER", "Cache unusable, refetching %04d-%02d", year, month);
  if (!fetchMonth(year, month)) {
    return false;
  }
  return parseDayFromFile(path, year, month, day, out);
}
