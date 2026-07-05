# PRAYER_FEATURE_SPEC.md

The full design and behavior for the prayer, dua, and tasbih feature. Read `CLAUDE.md` first for the device limits and golden rules.

Design source of truth: the approved mockup `Xteink X4 Prayer UI` (three frames, 480 x 800, grayscale). Follow its layout and spacing.

---

## 1. Screens

### Screen A, Lock and sleep screen (the always-on view)

Vertical layout, top to bottom. Coordinates are approximate on the 480 x 800 canvas. Match the design file for exact spacing.

1. Header band (top, about y 30 to 75): day and short date on one line (for example `MON 29 JUN`), Hijri date on the line below. Centered, small, letter spaced. A thin divider under it.
2. Next prayer hero (about y 90 to 190): a small `NEXT PRAYER` label, then the prayer name very large (for example `Asr`), then its time (for example `5:42 PM`). This is the focal point. No live countdown: the lock screen is a static snapshot painted at sleep time (see section 5), so any relative wording would go stale within minutes.
3. Prayer strip (about y 200 to 250): one horizontal row with all five prayers, each time under its name, in order Fajr, Dhuhr, Asr, Maghrib, Isha. The current next prayer sits inside a solid black filled pill with reversed white text.
4. Adhkar panel (about y 280 to 372): a bordered card holding one pre-rendered image. The image contains the Arabic line, a short English meaning, and a small source label. This panel is time-aware (see section 3).
5. Footer status (bottom, about y 438 to 480): a WiFi indicator, an honest `as of HH:MM` stamp (the wall-clock time this screen was painted), and a battery percentage, with a thin divider above. Never `updated Xm ago`: the screen cannot refresh while asleep, so a relative age would silently become a lie.

### Screen B, Tasbih (dhikr counter)

Reached by a physical button from the lock screen.

1. Small header `TASBIH`.
2. The current dhikr label (for example `SubhanAllah`).
3. A very large count number in the center, the dominant element.
4. A target line (for example `27 / 33`) and a progress row of small squares that fill in solid as the count rises.
5. A three-step cycle indicator, with the active step marked: SubhanAllah 33, Alhamdulillah 33, Allahu Akbar 34.
6. Button hints at the bottom mapped to the real buttons, for example count, reset, back.

When one step reaches its target, advance to the next step and reset the count. After Allahu Akbar 34, the cycle is complete; show a brief complete state, then reset to the start.

---

## 2. Data and APIs

The device makes only two kinds of network call: NTP for the clock, and Aladhan for prayer times.

### 2.1 Clock, NTP

- Use the standard ESP32 time functions with NTP servers such as `pool.ntp.org` and `time.google.com`.
- Timezone string for Dallas: `CST6CDT,M3.2.0,M11.1.0`. This handles daylight saving automatically. Do not hardcode a fixed offset.
- On boot, sync time. If NTP fails, fall back to the last known time persisted on the SD card and treat the clock as stale — stale time must never be shown or logged as if it were fresh. (The X4 has no RTC: deep sleep is a full power-off and the system clock dies with it.)

### 2.2 Prayer times, Aladhan API

Base: `https://api.aladhan.com/v1`

Preferred call, one month at a time so the device only hits the network about once a month:

```text
GET https://api.aladhan.com/v1/calendar/{YYYY}/{MM}?latitude=32.7767&longitude=-96.7970&method=2&timezonestring=America/Chicago
```

Simpler call, a single day:

```text
GET https://api.aladhan.com/v1/timings/{DD-MM-YYYY}?latitude=32.7767&longitude=-96.7970&method=2&timezonestring=America/Chicago
```

Fields we care about. Before you write parsing code, fetch one live response and inspect it, since the exact shape is authoritative, not this doc. As a guide, a day entry contains:

- `data.timings.Fajr`, `data.timings.Dhuhr`, `data.timings.Asr`, `data.timings.Maghrib`, `data.timings.Isha`, and also `Sunrise`. Values look like `"05:42 (CDT)"` or `"05:42"`, so strip any trailing timezone tag before parsing.
- `data.date.hijri.day`, `data.date.hijri.month.en`, `data.date.hijri.year` for the Hijri date shown in the header.
- `data.date.gregorian` for the Gregorian date.

Parsing notes:

- Times are 24 hour. Convert to 12 hour with AM and PM for display.
- Parse in a streaming or field-targeted way. Do not hold the entire month JSON in RAM at once. If needed, save the raw response to the SD card first, then read the fields you need.

### 2.3 Caching, so it works offline and saves battery

- Save the fetched month to the SD card, for example `/prayer/cache_{YYYY}_{MM}.json`.
- On boot, if the current month cache exists and covers today, use it and skip the network entirely.
- Refetch when the cache is missing, when the month changes, or when the user forces a refresh.
- If there is no WiFi and no cache, show the last known times plus a small offline marker in the footer.

---

## 3. Time-aware adhkar logic

The adhkar panel shows one pre-rendered image at a time, chosen by the clock and the prayer times.

- Morning set: from Fajr until Dhuhr. Show morning adhkar.
- Evening set: from Asr until Isha. Show evening adhkar.
- Rest of the day: rotate short Quran verses.
- Within whichever set is active, pick the item by day of year so it changes daily but stays stable through the day. Keep it simple and deterministic.

Keep a small manifest on the SD card that lists each image, its set (morning, evening, verse), and its order. The device reads the manifest, picks the right image, and draws it. The device never renders Arabic itself.

---

## 4. The Arabic image pipeline (runs on the laptop, not the device)

The ESP32-C3 cannot shape joined Arabic script well, so we pre-render every dua and verse into grayscale images on the laptop, using Python. This is Nouman's home turf.

Suggested tool: `tools/render_adhkar.py`

- Input: a small `adhkar.json` where each entry has `arabic`, `english`, `source`, and `set` (one of morning, evening, verse).
- Rendering: use Pillow with the Amiri font for Arabic (right to left), and a clean sans for the English and source line. Render to a grayscale image sized to fit the adhkar card, for example about 432 pixels wide, on a white background with near-black text so it reads on e-ink.
- Output: one image per entry into an assets folder that gets copied to the SD card, plus a manifest file listing them. Use stable, indexed filenames such as `morning_01.bmp`, `evening_01.bmp`, `verse_01.bmp`.
- Format: match whatever image format CrossPoint already draws most efficiently. If it uses BMP for covers, use BMP here too. Confirm during Phase 1.

Starter content, three authentic short items to seed `adhkar.json`:

- Morning, set morning: Arabic `اللَّهُمَّ بِكَ أَصْبَحْنَا`, English `O Allah, by You we enter the morning.`, source `Hisn al-Muslim`.
- Evening, set evening: Arabic `اللَّهُمَّ بِكَ أَمْسَيْنَا`, English `O Allah, by You we enter the evening.`, source `Hisn al-Muslim`.
- Verse, set verse: Arabic `حَسْبُنَا اللَّهُ وَنِعْمَ الْوَكِيلُ`, English `Allah is sufficient for us, the best Disposer of affairs.`, source `Al Imran 3:173`.

---

## 5. Refresh strategy for e-ink and battery

- Lock screen: a static snapshot painted once at sleep time. Phase 1 verified that deep sleep on the X4 is a full power-off (the battery latch is released, RTC domain included), so a timed wake every 20 to 30 minutes is impossible on battery — there is no timer left running to wake us. The screen shows absolute times plus the single `as of HH:MM` stamp from section 1, never a live countdown. A timer wake only works while docked on USB power; a docked-on-USB periodic refresh is a Phase 6 stretch idea, not part of this design.
- While the device is awake (or if the Phase 6 docked refresh ever lands): do a full clean refresh at each prayer boundary and when the adhkar item changes.
- Tasbih screen: full-frame FAST_REFRESH on each button press (~0.6s; the HAL exposes no partial refresh, true partial refresh is future work). Do a full clean refresh only when entering or leaving the screen.
- Never refresh in a busy loop. Sleep between updates to save the battery.

---

## 6. Edge cases to handle

- No WiFi: use cached times, show an offline marker, keep the clock running from the last NTP sync (there is no RTC on the X4).
- API failure or bad response: fall back to cache, log the error, do not crash the reader.
- Time not yet set: retry NTP, show a small syncing marker rather than wrong times.
- Day rollover: after Isha, the next prayer is tomorrow's Fajr. Handle the wrap correctly.
- Daylight saving change: rely on the timezone string, never a fixed offset.
- SD card missing or unreadable: fail gracefully, keep the stock reader usable.

---

## 7. Out of scope for now

Coffee window, weather, Urdu couplets, India clock, and Qibla direction. Do not add these. We may revisit later.
