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
4. Respect e-ink. Do a full refresh only when needed, such as a prayer change or a screen switch. Use partial refresh for the tasbih counter so each button press feels instant. Never redraw in a tight loop.
5. Never shape Arabic on the device. Arabic and Quran text are pre-rendered into images on the laptop (see the spec). The device only draws images plus Latin letters and numbers.
6. Match the existing CrossPoint code style, file layout, and drawing helpers. Reuse what already exists. Do not reinvent utilities that are already there.
7. The only network calls the device makes are NTP for the clock and the Aladhan API for prayer times. Nothing else.
8. Keep commits small and reviewable. Explain each change in plain language a beginner can follow.
9. When you are unsure how CrossPoint does something, search the codebase and show me the relevant code before you change it.

## The build map, fill this in during Phase 1

Leave this as TBD until Phase 1, then replace each line with the real file and function.

- Sleep screen is drawn in: TBD
- WiFi connect and network config lives in: TBD
- Button handling lives in: TBD
- Font loading and text drawing helpers: TBD
- SD card read and write helpers: TBD
- Settings and config storage: TBD
- Main loop and deep sleep or wake logic: TBD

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
