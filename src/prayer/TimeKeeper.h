#pragma once
#include <ctime>

/**
 * Owns timekeeping for the prayer feature. The X4 has no RTC and deep sleep is
 * a full power-off, so the system clock dies on every sleep and must be
 * re-acquired at each boot:
 *
 * - With WiFi: sync NTP (the configured POSIX TZ is applied first, so
 *   localtime handles daylight saving automatically), then persist a
 *   last-known-time marker to /.crosspoint/prayer_time.json.
 * - Without WiFi: restore the clock from the marker. The time is then usable
 *   for dates but flagged untrusted; stale time must never be shown or logged
 *   as if it were fresh.
 */
class TimeKeeper {
 private:
  static TimeKeeper instance;

  bool clockSet = false;   // system time was set this boot (NTP or marker)
  bool trusted = false;    // true only after a successful NTP sync this boot
  time_t markerEpoch = 0;  // epoch read from the marker, for reporting staleness

  // Private constructor for singleton
  TimeKeeper() = default;

  void applyTimezone() const;

 public:
  // Delete copy constructor and assignment
  TimeKeeper(const TimeKeeper&) = delete;
  TimeKeeper& operator=(const TimeKeeper&) = delete;

  // Get singleton instance
  static TimeKeeper& getInstance() { return instance; }

  // Sync the system clock from NTP. Requires WiFi to be connected; blocks for
  // up to ~10s waiting for the SNTP response. On success the time becomes
  // trusted and the marker is persisted. Returns false on timeout/no WiFi.
  bool syncFromNtp();

  // Restore the clock from the last-known-time marker on SD. The clock is set
  // but stays untrusted. Returns false if there is no usable marker.
  bool restoreFromMarker();

  // Write the current time to the marker file. Called automatically after an
  // NTP sync; also call after other proofs of progress (e.g. a successful
  // prayer-times fetch) so the marker tracks the freshest time we ever had.
  bool persistMarker() const;

  // Current local time (TZ and DST applied). False if the clock was never set
  // this boot - in that case `out` must not be used.
  bool currentLocalTime(tm& out) const;

  // True only when the clock came from NTP this boot. Untrusted time may be
  // shown for orientation but must always be labelled stale.
  bool isTimeTrusted() const { return trusted; }

  // Epoch recorded in the marker this clock was restored from (0 if none).
  time_t getMarkerEpoch() const { return markerEpoch; }
};

// Helper macro to access the time keeper
#define TIME_KEEPER TimeKeeper::getInstance()
