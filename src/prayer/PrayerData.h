#pragma once
#include <cstddef>
#include <cstdint>

/**
 * One day of prayer times, parsed lean from the cached Aladhan month file.
 * Times are minutes since local midnight so the schedule math is plain
 * integer arithmetic; formatting back to 12-hour text is a helper below.
 */
struct PrayerDay {
  // Indexes into times[], in chronological order. Sunrise is not a prayer but
  // is shown alongside them and later bounds the morning adhkar window.
  enum Timing : uint8_t { FAJR = 0, SUNRISE, DHUHR, ASR, MAGHRIB, ISHA, TIMING_COUNT };

  int16_t times[TIMING_COUNT] = {0};
  uint8_t hijriDay = 0;
  uint8_t hijriMonthNum = 0;  // 1-12; keys the English month-name lookup (0 = unknown)
  uint16_t hijriYear = 0;
  char hijriMonth[24] = "";     // UTF-8 month name from the API, e.g. "Muḥarram"
  char gregorianDate[11] = "";  // "DD-MM-YYYY" as returned by the API
};

/**
 * Fetching and caching of the Aladhan monthly calendar, and lean per-day
 * parsing out of the cache. The raw API response is streamed straight to
 * /.crosspoint/prayer/cache_YYYY_MM.json and never held in RAM; reads go
 * through an ArduinoJson filter that keeps only the handful of fields above.
 */
namespace PrayerData {

// Display name for a PrayerDay::Timing index. These double as the JSON keys
// in the API's "timings" object.
const char* timingName(uint8_t timing);

// "HH:MM" or "HH:MM (CDT)" -> minutes since midnight, or -1 when unparseable.
// Trailing timezone tags are ignored.
int parseTimeToMinutes(const char* text);

// Minutes since midnight -> "5:42 PM". Buffer must hold at least 9 bytes.
void formatMinutes12h(int minutes, char* buf, size_t bufSize);

// Ensure the month's calendar is cached on SD, fetching from the Aladhan API
// only when the cache file is missing (and allowNetwork permits it).
bool ensureMonthCached(int year, int month, bool allowNetwork);

// Fetch the month unconditionally. The cache is replaced only after a
// complete download, and the old month is kept as a fallback until the new
// one is in place, so a failed fetch never leaves the device without a
// cache. Requires WiFi to be connected.
bool fetchMonth(int year, int month);

// Load one day (1-based day of month) from the month cache. When the cache is
// missing it is fetched; when it is corrupt it is refetched once - both only
// if allowNetwork is set. Returns false when no usable data can be had.
bool loadDay(int year, int month, int day, bool allowNetwork, PrayerDay& out);

}  // namespace PrayerData
