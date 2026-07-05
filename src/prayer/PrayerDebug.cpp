#include "PrayerDebug.h"

#ifdef PRAYER_DEBUG_PIPELINE

#include <Logging.h>
#include <WiFi.h>

#include <ctime>

#include "PrayerConfigStore.h"
#include "PrayerData.h"
#include "PrayerSchedule.h"
#include "TimeKeeper.h"
#include "WifiCredentialStore.h"

namespace {

bool connectWifi() {
  // The credential store is normally loaded lazily by WifiSelectionActivity;
  // at end-of-setup nobody has done that yet.
  WIFI_STORE.loadFromFile();

  const WifiCredential* cred = nullptr;
  if (!WIFI_STORE.getLastConnectedSsid().empty()) {
    cred = WIFI_STORE.findCredential(WIFI_STORE.getLastConnectedSsid());
  }
  if (!cred && !WIFI_STORE.getCredentials().empty()) {
    cred = &WIFI_STORE.getCredentials().front();
  }
  if (!cred) {
    LOG_INF("PRAYER", "FAIL PATH no WiFi: no saved credentials, running offline");
    return false;
  }

  LOG_INF("PRAYER", "Connecting to WiFi '%s'", cred->ssid.c_str());
  // Mirror WifiSelectionActivity::attemptConnection(), the one join path
  // proven on this hardware: suppress NVS auto-connect, abort any in-progress
  // SDK connect attempt, and give the driver a beat before begin().
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true);
  delay(100);
  if (cred->password.empty()) {
    WiFi.begin(cred->ssid.c_str());
  } else {
    WiFi.begin(cred->ssid.c_str(), cred->password.c_str());
  }

  wl_status_t status = WL_IDLE_STATUS;
  for (int i = 0; i < 150; i++) {  // up to 15 seconds, matching CONNECTION_TIMEOUT_MS
    status = WiFi.status();
    if (status == WL_CONNECTED) {
      LOG_INF("PRAYER", "WiFi connected, IP %s", WiFi.localIP().toString().c_str());
      return true;
    }
    if (status == WL_CONNECT_FAILED || status == WL_NO_SSID_AVAIL) {
      break;  // definitive failure - waiting longer won't help
    }
    delay(100);
  }
  LOG_ERR("PRAYER", "FAIL PATH no WiFi: connect to '%s' failed (status %d%s), running offline", cred->ssid.c_str(),
          static_cast<int>(status),
          status == WL_NO_SSID_AVAIL    ? " = network not found"
          : status == WL_CONNECT_FAILED ? " = rejected, wrong password?"
          : status == WL_IDLE_STATUS    ? " = still idle"
                                        : " = timed out");
  return false;
}

void disconnectWifi() {
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    LOG_INF("PRAYER", "WiFi torn down");
  }
}

void logReport(const PrayerScheduleInfo& info, const tm& now, bool stale) {
  char timeBuf[16];

  LOG_INF("PRAYER", "----- Prayer report -----");
  if (stale) {
    tm marker = {};
    const time_t markerEpoch = TIME_KEEPER.getMarkerEpoch();
    localtime_r(&markerEpoch, &marker);
    LOG_INF("PRAYER", "WARNING: clock is STALE (restored from marker written %04d-%02d-%02d %02d:%02d)",
            marker.tm_year + 1900, marker.tm_mon + 1, marker.tm_mday, marker.tm_hour, marker.tm_min);
  }
  LOG_INF("PRAYER", "Now: %04d-%02d-%02d %02d:%02d local (%s)", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday,
          now.tm_hour, now.tm_min, stale ? "STALE" : "NTP-trusted");
  LOG_INF("PRAYER", "Hijri date: %u %s %u AH (Gregorian %s)", info.today.hijriDay, info.today.hijriMonth,
          info.today.hijriYear, info.today.gregorianDate);

  for (uint8_t i = 0; i < PrayerDay::TIMING_COUNT; i++) {
    PrayerData::formatMinutes12h(info.today.times[i], timeBuf, sizeof(timeBuf));
    LOG_INF("PRAYER", "  %-8s %s", PrayerData::timingName(i), timeBuf);
  }

  if (info.nextKnown) {
    PrayerData::formatMinutes12h(info.nextTimeMinutes, timeBuf, sizeof(timeBuf));
    LOG_INF("PRAYER", "Next prayer: %s%s at %s, in %dh %02dm (%d min)%s", PrayerData::timingName(info.nextTiming),
            info.nextIsTomorrow ? " (tomorrow)" : "", timeBuf, info.minutesUntilNext / 60, info.minutesUntilNext % 60,
            info.minutesUntilNext, stale ? " [computed from the STALE clock]" : "");
  } else {
    LOG_INF("PRAYER", "Next prayer: unknown (after Isha and tomorrow's data is unavailable)");
  }
  LOG_INF("PRAYER", "-------------------------");
}

}  // namespace

void PrayerDebug::runOnce() {
  LOG_INF("PRAYER", "===== Phase 2 pipeline start (heap: %u) =====", static_cast<unsigned>(ESP.getFreeHeap()));

  PRAYER_CONFIG.loadFromFile();

  const bool wifiUp = connectWifi();

  // Time recovery: NTP when online, the last-known marker otherwise.
  bool timeOk = false;
  if (wifiUp) {
    timeOk = TIME_KEEPER.syncFromNtp();
  }
  if (!timeOk) {
    timeOk = TIME_KEEPER.restoreFromMarker();
  }

  tm now = {};
  if (!timeOk || !TIME_KEEPER.currentLocalTime(now)) {
    LOG_ERR("PRAYER", "FAIL PATH no time: NTP failed and no usable marker - cannot even pick a month to load");
    disconnectWifi();
    LOG_INF("PRAYER", "===== Phase 2 pipeline end =====");
    return;
  }
  const bool stale = !TIME_KEEPER.isTimeTrusted();

  // Make sure this month is cached. On the last day of the month also grab
  // next month while WiFi is up, so the after-Isha wrap to tomorrow's Fajr
  // works across the boundary; that extra fetch failing is not an error.
  PrayerData::ensureMonthCached(now.tm_year + 1900, now.tm_mon + 1, wifiUp);
  tm tomorrow = now;
  tomorrow.tm_mday += 1;
  tomorrow.tm_hour = 12;
  tomorrow.tm_min = 0;
  tomorrow.tm_sec = 0;
  mktime(&tomorrow);
  if (wifiUp && tomorrow.tm_mon != now.tm_mon) {
    if (!PrayerData::ensureMonthCached(tomorrow.tm_year + 1900, tomorrow.tm_mon + 1, true)) {
      LOG_INF("PRAYER", "Next month prefetch failed, continuing without it");
    }
  }

  PrayerScheduleInfo info;
  if (!PrayerSchedule::build(now, wifiUp, info)) {
    LOG_ERR("PRAYER", "FAIL PATH no cache: no usable prayer data for today (cache missing/corrupt, no network)");
    disconnectWifi();
    LOG_INF("PRAYER", "===== Phase 2 pipeline end =====");
    return;
  }

  logReport(info, now, stale);

  disconnectWifi();
  LOG_INF("PRAYER", "===== Phase 2 pipeline end (heap: %u) =====", static_cast<unsigned>(ESP.getFreeHeap()));
}

#endif  // PRAYER_DEBUG_PIPELINE
