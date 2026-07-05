# PRAYER_CLAUDE.md, CrossPoint Prayer Build

This file is your always-on memory for this project. Read it fully at the start of every session, then read `PRAYER_FEATURE_SPEC.md` when you need feature detail.

## What we are building

A custom feature added to the CrossPoint firmware for the Xteink X4 pocket e-ink reader. It adds:

1. An always-on sleep screen showing prayer times (next prayer, countdown, and a strip of all five).
2. A time-aware dua and adhkar panel that rotates through morning adhkar, evening adhkar, and short Quran verses.
3. A tasbih (dhikr) counter driven by a physical button.

This is a fork of CrossPoint. The existing e-reader features must keep working. All of our changes are additive.

## The device, hard limits you must respect

- MCU: ESP32-C3, single core, roughly 400 KB usable RAM. Keep memory use tiny.
- Screen: 480 x 800 pixels, e-ink, portrait, 16 levels of gray. Slow refresh. No color, no animation.
- Connectivity: 2.4 GHz WiFi only.
- Storage: microSD card. Use it to cache data and to store pre-rendered images.
- Input: physical buttons (page up, page down, power, confirm, back). Exact mapping is discovered in Phase 1.
- Build system: PlatformIO with the Arduino or ESP-IDF framework, C++.

## Golden rules for you (Claude Code)

1. Work on a branch named `feature/prayer`. Never commit straight to the main branch.
2. Do not break existing reading features. Additive changes only.
3. Respect RAM. Cache to the SD card, stream data, avoid large in-memory buffers. Do not load big JSON blobs into RAM if you can parse them in a streaming way.
4. Respect e-ink. Do a full refresh only when needed, such as a prayer change or a screen switch. Use fast refresh for the tasbih counter so each press feels quick - full-frame FAST_REFRESH in v1, since the HAL exposes no partial refresh (Phase 1 finding). Never redraw in a tight loop.
5. Never shape Arabic on the device. Arabic and Quran text are pre-rendered into images on the laptop (see the spec). The device only draws images plus Latin letters and numbers.
6. Match the existing CrossPoint code style, file layout, and drawing helpers. Reuse what already exists. Do not reinvent utilities that are already there.
7. The only network calls the device makes are NTP for the clock and the Aladhan API for prayer times. Nothing else.
8. Keep commits small and reviewable. Explain each change in plain language a beginner can follow.
9. When you are unsure how CrossPoint does something, search the codebase and show me the relevant code before you change it.

## The build map (filled in during Phase 1, verified against tag 1.4.1)

- Sleep screen is drawn in: `src/activities/boot_sleep/SleepActivity.{h,cpp}` — `onEnter()` switches on `SETTINGS.sleepScreen` (`SLEEP_SCREEN_MODE` enum in `src/CrossPointSettings.h:20-29`: DARK/LIGHT/CUSTOM/COVER/BLANK/COVER_CUSTOM/QUICK_RESUME). BMP-from-SD path: `renderCustomSleepScreen()` (`/sleep.bmp`, else `/.sleep/` or `/sleep/` folder) → `renderBitmapSleepScreen()` (4-gray pipeline at lines 215-246). Entered via `ActivityManager::goToSleep()` ← `enterDeepSleep()` in `src/main.cpp:237`. Renders once in `onEnter()` (Portrait only, HALF_REFRESH), then power-off — no loop() ticks. Add a prayer lock screen as a new `SLEEP_SCREEN_MODE` arm in this switch.
- WiFi connect and network config lives in: `src/activities/network/WifiSelectionActivity.cpp` — `attemptConnection()` has the only `WiFi.begin()` in the tree; reuse via `startActivityForResult()`. Saved creds: `src/WifiCredentialStore.*` (`WIFI_STORE`, `/.crosspoint/wifi.json`, max 8). Web config server: `src/network/CrossPointWebServer.*` (port 80 + WS 81, also AP mode). HTTPS client: `src/network/HttpDownloader.*` (esp_http_client, CA-bundle verified — api.aladhan.com works; `fetchUrl()` to string, `downloadToFile()` streams to SD).
- Button handling lives in: `open-x4-sdk/libs/hardware/InputManager/` (two ADC resistor ladders GPIO1/GPIO2 + power on GPIO3, 5 ms debounce, edge events) → `lib/hal/HalGPIO.*` (global `gpio`, BTN_BACK..BTN_POWER = 0..6) → `src/MappedInputManager.*` (logical `Button` enum — always use this; front buttons are user-remappable). `gpio.update()` runs once per frame in `main.cpp` loop(); activities poll `mappedInput.wasPressed(...)` in their `loop()` and must NOT call update() themselves. One press = one `wasPressed()` — right primitive for tasbih counting. Only one button per ladder detects at a time (no front+front chords); Power and Power+Down are claimed by main.cpp.
- Font loading and text drawing helpers: global `EpdFont`/`EpdFontFamily` objects in `src/main.cpp:46-108`, registered in `setupFonts()` via `renderer.insertFont(ID, family)`; IDs in `src/fontIds.h` (script-generated — run `lib/EpdFont/scripts/build-font-ids.sh`, never hand-edit). Text API: `lib/GfxRenderer/GfxRenderer.h` — `drawText`, `drawCenteredText` (full-width), `getTextWidth`, `wrappedText`; themed widgets via `GUI` macro = `UITheme::getInstance().getTheme()` (`src/components/UITheme.h:40`) → `BaseTheme` (drawHeader/drawStatusBar/drawBatteryLeft/drawButtonHints...). Largest built-in font is 18 pt (≈51 px line) — a hero countdown needs a generated bigger font (fontconvert.py) or pre-rendered digit BMPs.
- SD card read and write helpers: `lib/hal/HalStorage.*` — `Storage` singleton macro, `openFileForRead/Write(module, path, HalFile&)`, recursive-mutex-guarded (SdFat is not thread-safe; never bypass). `HalFile` is move-only; DESTRUCTOR_CLOSES_FILE convention (no close() on locals). Wraps `open-x4-sdk/libs/hardware/SDCardManager` (SD_CS pin 12, 40 MHz). Init at `src/main.cpp:338` (`Storage.begin()`); stores load right after (line 347+) — boot hook for a prayer store. App-data pattern: JSON under `/.crosspoint/` with `Storage.mkdir` before save. `Storage.readFile()` caps at 50 KB.
- Settings and config storage: `src/CrossPointSettings.h` — fields are public `uint8_t` members with defaults (SETTINGS macro); UI+serialization metadata list in `src/SettingsList.h` `getSettingsList()`; JSON I/O in `src/JsonSettingsIO.cpp` → `/.crosspoint/settings.json` (legacy settings.bin auto-migrates). New scalar setting = field + SettingInfo entry + i18n StrId in `lib/I18n/translations/*.yaml`; new fields are backward-compatible automatically; enum options append-only. Save convention: mutate SETTINGS in RAM, `SETTINGS.saveToFile()` once on activity exit. NVS is used ONLY for X3/X4 detection in HalGPIO — never for feature data.
- Main loop and deep sleep or wake logic: `src/main.cpp` — `setup()` (full boot every wake), `loop()` (gpio.update → screenshot/power-button/auto-sleep handling → `activityManager.loop()`), `enterDeepSleep()`. Screens are `Activity` subclasses (`src/activities/Activity.h`: onEnter/loop/render/onExit + preventAutoSleep) managed by `src/activities/ActivityManager.*` (unique_ptr + back-stack, deferred push/pop/replace; `render(RenderLock&&)` runs on a dedicated FreeRTOS render task — draw only in render(), signal with requestUpdate()). Deep sleep: `lib/hal/HalPowerManager.cpp::startDeepSleep()` pulls GPIO13 battery latch low — **MCU fully powers off (no RTC domain)**; only wake source is the power button (GPIO3), and wake is a full reboot. Auto-sleep timeout: `SETTINGS.getSleepTimeoutMs()`, veto via `preventAutoSleep()`.

## Phase 1 verified constraints (these shape Phases 2-6)

1. **No self-wake on battery, period.** Deep sleep cuts the battery latch (GPIO13); even a timer wake (zero `esp_sleep_enable_timer_wakeup` hits repo-wide) would only fire on USB power. The spec's "wake every 20-30 min to refresh the countdown" is only possible docked on USB; on battery the lock screen is a static snapshot painted at sleep time. Design Phase 3/6 accordingly.
2. **X4 has no RTC and time dies with every sleep.** The DS3231 + `HalClock` NTP path is X3-only (`gpio.deviceIsX3()` gate). On X4, system time must be re-acquired at every boot: NTP over WiFi (raw esp_sntp pattern exists ungated in `KOReaderSyncActivity.cpp:33`) + last-known-time persisted to SD as a fallback marker. No timezone support exists anywhere (`configTzTime("UTC0")`) — the prayer feature owns its own TZ/DST handling.
3. **The repo's own CLAUDE.md is stale about activities** (cites raw `enterNewActivity()/exitActivity()` in main.cpp and `mappedInput.update()` in activity loop — neither exists at 1.4.1). Trust `ActivityManager` + this build map.
4. **Refresh:** no HAL-exposed partial refresh; `EInkDisplay::displayWindow` exists SDK-side only (x/w multiples of 8, physical coords, X3 falls back to full FAST) and would need plumbing through HalDisplay+GfxRenderer. Tasbih v1 should use full-frame `displayBuffer(FAST_REFRESH)`; sleep paths use HALF_REFRESH (~1.7 s).
5. **Images:** uncompressed BMP only (1/2/4/8/24/32 bpp, streamed row-by-row — never whole-image-in-RAM). Pre-render adhkar as 2-bit 4-gray palette BMPs at exact pixel size (`drawBitmap` downscales but never enlarges). Interactive grayscale screens must wrap passes in `storeBwBuffer()/restoreBwBuffer()` (SleepActivity skips this only because power-off follows). Grayscale is silently skipped when `sleepScreenCoverFilter != NO_FILTER`. Simple reference viewer: `src/activities/util/BmpViewerActivity.cpp`.
6. **Fetch-JSON RAM-safe pattern** (Phase 2): `HttpDownloader::downloadToFile()` → temp file on SD → `deserializeJson` directly from the open `HalFile` (see `FontDownloadActivity.cpp:72-96`); download to `.tmp` then rename. Month-sized Aladhan JSON exceeds the 50 KB `readFile` cap — stream-parse or store per-day/filtered.
7. **Settings scalars must be uint8_t** (`SettingInfo::valuePtr` type). Lat/long/offsets need bias-encoding (see `clockUtcOffsetQ`), a `char[]` string field, or a separate `/.crosspoint/prayer.json` store (KOReaderCredentialStore pattern is the precedent).
8. **Sleep-screen hook contract:** exactly one blocking `onEnter()` — all SD reads and drawing must finish inside it; always Portrait; writes APP_STATE to SD as a side effect. Countdown text is "as of sleep time" unless USB-docked timed wake exists.

## Build phases and definition of done

- Phase 0, Workshop: my own build of stock CrossPoint compiles and boots on the device, unchanged.
- Phase 1, Map: the build map above is filled in with real files and functions.
- Phase 2, Data: a serial log prints today's five prayer times, the next prayer, the countdown, and the Hijri date.
- Phase 3, Face: the morning lock screen from the design renders on the real device.
- Phase 4, Soul: dua and adhkar images display and switch by time of day.
- Phase 5, Beads: the tasbih counter works on a button using partial refresh.
- Phase 6, Finish: timed wake refresh, full redraw at each prayer change, a battery sanity check, then daily use.

## My settings

- City: Dallas area, Texas, USA.
- Coordinates: the repo ships generic Dallas city-center defaults; the exact location is set privately in /.crosspoint/prayer.json on the SD card.
- Timezone: America/Chicago, which handles daylight saving automatically.
- Prayer calculation method: ISNA, which is Aladhan method 2, unless I say otherwise.

## How we work together

- Move one phase at a time. Do not jump ahead.
- At the end of each phase, tell me what changed, how to test it, and what the next phase needs.
- If something is risky, stop and ask before doing it.
