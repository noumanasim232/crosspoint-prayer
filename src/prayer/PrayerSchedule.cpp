#include "PrayerSchedule.h"

#include <Logging.h>

#include <algorithm>
#include <iterator>

bool PrayerSchedule::build(const tm& now, bool allowNetwork, PrayerScheduleInfo& out) {
  const int year = now.tm_year + 1900;
  const int month = now.tm_mon + 1;
  const int day = now.tm_mday;

  if (!PrayerData::loadDay(year, month, day, allowNetwork, out.today)) {
    LOG_ERR("PRAYER", "No prayer data for today (%04d-%02d-%02d)", year, month, day);
    return false;
  }

  const int nowMinutes = now.tm_hour * 60 + now.tm_min;

  // The five prayers in chronological order; Sunrise is not a prayer.
  static constexpr uint8_t PRAYERS[] = {PrayerDay::FAJR, PrayerDay::DHUHR, PrayerDay::ASR, PrayerDay::MAGHRIB,
                                        PrayerDay::ISHA};
  const uint8_t* next = std::find_if(std::begin(PRAYERS), std::end(PRAYERS),
                                     [&](uint8_t timing) { return out.today.times[timing] > nowMinutes; });
  if (next != std::end(PRAYERS)) {
    out.nextKnown = true;
    out.nextTiming = *next;
    out.nextIsTomorrow = false;
    out.nextTimeMinutes = out.today.times[*next];
    out.minutesUntilNext = out.today.times[*next] - nowMinutes;
    return true;
  }

  // After Isha: the next prayer is tomorrow's Fajr, possibly in next month's
  // cache. mktime() normalizes the day overflow across month and year ends;
  // fixing the time to noon keeps the date math clear of DST transitions.
  tm tomorrow = now;
  tomorrow.tm_mday += 1;
  tomorrow.tm_hour = 12;
  tomorrow.tm_min = 0;
  tomorrow.tm_sec = 0;
  mktime(&tomorrow);

  PrayerDay tomorrowDay;
  if (!PrayerData::loadDay(tomorrow.tm_year + 1900, tomorrow.tm_mon + 1, tomorrow.tm_mday, allowNetwork, tomorrowDay)) {
    LOG_ERR("PRAYER", "After Isha but tomorrow's data is unavailable");
    // Reset every next* field so a reused struct can't leak stale values.
    out.nextKnown = false;
    out.nextTiming = PrayerDay::FAJR;
    out.nextIsTomorrow = false;
    out.nextTimeMinutes = 0;
    out.minutesUntilNext = 0;
    return true;  // today's times are still valid on their own
  }

  out.nextKnown = true;
  out.nextTiming = PrayerDay::FAJR;
  out.nextIsTomorrow = true;
  out.nextTimeMinutes = tomorrowDay.times[PrayerDay::FAJR];
  // Plain wall-clock arithmetic; on the two DST nights a year this can be off
  // by an hour, which a later NTP-synced wake corrects on its own.
  out.minutesUntilNext = (24 * 60 - nowMinutes) + tomorrowDay.times[PrayerDay::FAJR];
  return true;
}
