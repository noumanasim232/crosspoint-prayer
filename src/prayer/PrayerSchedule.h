#pragma once
#include <ctime>

#include "PrayerData.h"

/**
 * Answer to "what is next?" for one moment in time. `today` is always filled
 * when build() returns true; the next-prayer fields are only meaningful when
 * nextKnown is set (the after-Isha wrap needs tomorrow's data, which can be
 * unavailable offline at a month boundary).
 */
struct PrayerScheduleInfo {
  PrayerDay today;
  bool nextKnown = false;
  uint8_t nextTiming = PrayerDay::FAJR;  // PrayerDay::Timing of the next prayer (never SUNRISE)
  bool nextIsTomorrow = false;           // set after Isha: the next prayer is tomorrow's Fajr
  int16_t nextTimeMinutes = 0;           // wall-clock minutes since midnight, on the next prayer's own day
  int minutesUntilNext = 0;              // minutes from `now` until the next prayer
};

namespace PrayerSchedule {

// Build the schedule for the given local time. allowNetwork permits fetching
// missing month caches (today's, and tomorrow's across a month boundary).
// Returns false when today's times cannot be had at all.
bool build(const tm& now, bool allowNetwork, PrayerScheduleInfo& out);

}  // namespace PrayerSchedule
