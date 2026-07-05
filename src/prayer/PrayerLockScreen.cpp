#include "PrayerLockScreen.h"

#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <cctype>
#include <cstdio>
#include <ctime>

#include "PrayerConfigStore.h"
#include "PrayerData.h"
#include "PrayerSchedule.h"
#include "TimeKeeper.h"
#include "fontIds.h"

namespace {

// Locked decision: Hijri month names come from this 12-entry English lookup
// by month number. The API's accented names (e.g. "Muḥarram") must never go
// through the fonts - the built-in glyph set has no combining-dot characters.
constexpr const char* HIJRI_MONTHS[12] = {
    "Muharram", "Safar",  "Rabi al-Awwal", "Rabi al-Thani", "Jumada al-Ula", "Jumada al-Akhirah",
    "Rajab",    "Shaban", "Ramadan",       "Shawwal",       "Dhul Qadah",    "Dhul Hijjah"};
constexpr const char* WEEKDAYS[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
constexpr const char* MONTHS[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

// Vertical layout on the 480x800 portrait canvas. The spec's approximate
// bands are given on a 480-tall sketch; these are those bands scaled x5/3 and
// tuned so the hero image (440x120) and its time line fit. The adhkar card
// (Phase 4) gets rows ~480-690 - everything below the strip stays clear of it
// so the panel can drop in without moving anything.
constexpr int HEADER_DATE_Y = 40;   // day + Gregorian date line (top of line)
constexpr int HEADER_HIJRI_Y = 80;  // Hijri date line
constexpr int HEADER_DIVIDER_Y = 120;
constexpr int HERO_LABEL_Y = 148;  // small NEXT PRAYER label
constexpr int HERO_IMAGE_Y = 184;  // 440x120 pre-rendered name image
constexpr int HERO_TIME_Y = 312;   // hero time in the digits font
constexpr int STRIP_Y = 392;       // five-prayer strip band
constexpr int STRIP_H = 64;
constexpr int STRIP_NAME_Y = STRIP_Y + 10;
constexpr int STRIP_TIME_Y = STRIP_Y + 38;
// Rows ~480-690: reserved for the Phase 4 adhkar card. Intentionally empty.
constexpr int FOOTER_DIVIDER_Y = 728;
constexpr int FOOTER_TEXT_Y = 744;

constexpr int DIVIDER_INSET = 40;  // dividers run inset from both edges
constexpr int FOOTER_INSET = 40;   // footer text aligns with the dividers
constexpr int PILL_RADIUS = 10;

constexpr char ASSET_DIR[] = "/.crosspoint/prayer/assets";

// The five prayers in strip order (Sunrise is shown on no strip cell).
constexpr uint8_t STRIP_PRAYERS[5] = {PrayerDay::FAJR, PrayerDay::DHUHR, PrayerDay::ASR, PrayerDay::MAGHRIB,
                                      PrayerDay::ISHA};

void heroAssetPath(uint8_t timing, char* buf, size_t bufSize) {
  snprintf(buf, bufSize, "%s/%s.bmp", ASSET_DIR, PrayerData::timingName(timing));
  // Asset files are named in lowercase (fajr.bmp ... isha.bmp); the rest of
  // the path is lowercase already.
  for (char* p = buf; *p; p++) {
    *p = static_cast<char>(tolower(static_cast<unsigned char>(*p)));
  }
}

void drawHeader(const GfxRenderer& renderer, const tm& now, const PrayerDay& today) {
  char line[48];
  snprintf(line, sizeof(line), "%s %02d %s", WEEKDAYS[now.tm_wday % 7], now.tm_mday, MONTHS[now.tm_mon % 12]);
  renderer.drawCenteredText(UI_12_FONT_ID, HEADER_DATE_Y, line, true, EpdFontFamily::BOLD);

  if (today.hijriMonthNum >= 1 && today.hijriMonthNum <= 12) {
    snprintf(line, sizeof(line), "%u %s %u AH", today.hijriDay, HIJRI_MONTHS[today.hijriMonthNum - 1], today.hijriYear);
  } else {
    // Older cache parse without the month number: keep the header honest with
    // the fields we do have rather than dropping the whole line.
    snprintf(line, sizeof(line), "%u AH", today.hijriYear);
  }
  renderer.drawCenteredText(UI_10_FONT_ID, HEADER_HIJRI_Y, line);

  renderer.drawLine(DIVIDER_INSET, HEADER_DIVIDER_Y, renderer.getScreenWidth() - DIVIDER_INSET, HEADER_DIVIDER_Y);
}

// Draws the hero image and time. Called once in BW mode (grays paint black)
// and once per grayscale plane, where the same draw calls nudge the
// antialiased edge pixels to their true grays; positions must match exactly.
void drawHeroImageAndTime(const GfxRenderer& renderer, const Bitmap& heroBmp, const char* timeText) {
  const int imageX = (renderer.getScreenWidth() - heroBmp.getWidth()) / 2;
  renderer.drawBitmap(heroBmp, imageX, HERO_IMAGE_Y, heroBmp.getWidth(), heroBmp.getHeight());
  renderer.drawCenteredText(PRAYER_DIGITS_FONT_ID, HERO_TIME_Y, timeText);
}

void drawStrip(const GfxRenderer& renderer, const PrayerScheduleInfo& info) {
  const int screenW = renderer.getScreenWidth();
  const int cellW = (screenW - 2 * (screenW / 24)) / 5;  // 88px on the 480 canvas
  const int stripX = (screenW - cellW * 5) / 2;

  char timeText[12];
  for (int i = 0; i < 5; i++) {
    const uint8_t timing = STRIP_PRAYERS[i];
    const int cellX = stripX + i * cellW;
    // After Isha the next prayer is tomorrow's Fajr: the pill sits on the
    // Fajr cell (the hero carries tomorrow's exact time; the strip keeps
    // showing today's five times).
    const bool isNext = info.nextKnown && timing == info.nextTiming;

    if (isNext) {
      renderer.fillRoundedRect(cellX + 1, STRIP_Y, cellW - 2, STRIP_H, PILL_RADIUS, Color::Black);
    }

    const char* name = PrayerData::timingName(timing);
    const auto style = isNext ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int nameW = renderer.getTextWidth(UI_10_FONT_ID, name, style);
    renderer.drawText(UI_10_FONT_ID, cellX + (cellW - nameW) / 2, STRIP_NAME_Y, name, !isNext, style);

    PrayerData::formatMinutes12h(info.today.times[timing], timeText, sizeof(timeText));
    const int timeW = renderer.getTextWidth(SMALL_FONT_ID, timeText);
    renderer.drawText(SMALL_FONT_ID, cellX + (cellW - timeW) / 2, STRIP_TIME_Y, timeText, !isNext);
  }
}

void drawFooter(const GfxRenderer& renderer, const tm& now) {
  const int screenW = renderer.getScreenWidth();
  renderer.drawLine(DIVIDER_INSET, FOOTER_DIVIDER_Y, screenW - DIVIDER_INSET, FOOTER_DIVIDER_Y);

  // The honesty stamp: the wall-clock time this static screen was painted.
  // With an untrusted (marker-restored) clock the times above still follow
  // that stale clock, but the stamp must carry the truth instead.
  char stamp[32];
  if (TIME_KEEPER.isTimeTrusted()) {
    char timeText[12];
    PrayerData::formatMinutes12h(now.tm_hour * 60 + now.tm_min, timeText, sizeof(timeText));
    snprintf(stamp, sizeof(stamp), tr(STR_AS_OF_TIME), timeText);
  } else {
    snprintf(stamp, sizeof(stamp), "%s", tr(STR_TIME_NOT_SYNCED));
  }
  renderer.drawText(SMALL_FONT_ID, FOOTER_INSET, FOOTER_TEXT_Y, stamp);

  char battery[8];
  snprintf(battery, sizeof(battery), "%u%%", static_cast<unsigned>(powerManager.getBatteryPercentage()));
  const int batteryW = renderer.getTextWidth(SMALL_FONT_ID, battery);
  renderer.drawText(SMALL_FONT_ID, screenW - FOOTER_INSET - batteryW, FOOTER_TEXT_Y, battery);
}

}  // namespace

bool PrayerLockScreen::render(GfxRenderer& renderer) {
  // ---- Gather every prerequisite before touching the framebuffer, so a ----
  // ---- failed attempt leaves the screen free for the fallback path.    ----

  // The cache validates itself against the configured location/method, so the
  // config must be loaded first. SD-only; writes defaults once if missing.
  PRAYER_CONFIG.loadFromFile();

  tm now = {};
  if (!TIME_KEEPER.currentLocalTime(now)) {
    // The X4 has no RTC, so the clock dies with every power-off. If nothing
    // synced it this boot, restore the last-known-time marker from SD (still
    // cache-only). The restored clock stays flagged untrusted.
    TIME_KEEPER.restoreFromMarker();
    if (!TIME_KEEPER.currentLocalTime(now)) {
      LOG_ERR("PRAYER", "Lock screen skipped: no usable clock (no sync this boot, no marker on SD)");
      return false;
    }
  }

  PrayerScheduleInfo info;
  if (!PrayerSchedule::build(now, /*allowNetwork=*/false, info)) {
    LOG_ERR("PRAYER", "Lock screen skipped: no cached prayer data for today");
    return false;
  }
  if (!info.nextKnown) {
    LOG_ERR("PRAYER", "Lock screen skipped: after Isha and tomorrow's Fajr is not cached");
    return false;
  }

  char heroPath[64];
  heroAssetPath(info.nextTiming, heroPath, sizeof(heroPath));
  HalFile heroFile;
  if (!Storage.openFileForRead("PRAYER", heroPath, heroFile)) {
    LOG_ERR("PRAYER", "Lock screen skipped: hero image %s missing on SD", heroPath);
    return false;
  }
  Bitmap heroBmp(heroFile);
  const auto bmpErr = heroBmp.parseHeaders();
  if (bmpErr != BmpReaderError::Ok) {
    LOG_ERR("PRAYER", "Lock screen skipped: hero image %s unreadable (%s)", heroPath, Bitmap::errorToString(bmpErr));
    return false;
  }

  // ---- All prerequisites in hand: paint. ----
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  char heroTime[12];
  PrayerData::formatMinutes12h(info.nextTimeMinutes, heroTime, sizeof(heroTime));

  renderer.clearScreen();
  drawHeader(renderer, now, info.today);
  renderer.drawCenteredText(UI_10_FONT_ID, HERO_LABEL_Y, tr(STR_NEXT_PRAYER));
  drawHeroImageAndTime(renderer, heroBmp, heroTime);
  drawStrip(renderer, info);
  drawFooter(renderer, now);

  // Same grayscale pipeline as the custom sleep screen: display the BW frame
  // as the base, then redraw only the antialiased hero (image + digits) into
  // each grayscale plane and nudge those pixels to their true grays. Power-off
  // follows, so no storeBwBuffer/restoreBwBuffer bracketing is needed here.
  renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);

  heroBmp.rewindToData();
  renderer.clearScreen(0x00);
  renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
  drawHeroImageAndTime(renderer, heroBmp, heroTime);
  renderer.copyGrayscaleLsbBuffers();

  heroBmp.rewindToData();
  renderer.clearScreen(0x00);
  renderer.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
  drawHeroImageAndTime(renderer, heroBmp, heroTime);
  renderer.copyGrayscaleMsbBuffers();

  renderer.displayGrayBuffer();
  renderer.setRenderMode(GfxRenderer::BW);

  LOG_INF("PRAYER", "Lock screen painted: next %s%s at %s", PrayerData::timingName(info.nextTiming),
          info.nextIsTomorrow ? " (tomorrow)" : "", heroTime);
  return true;
}
