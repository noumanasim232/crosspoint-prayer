#pragma once

class GfxRenderer;

/**
 * The Phase 3 prayer lock screen: header with both dates, the big hero prayer
 * name and time, the five-prayer strip with an inverted pill on the next
 * prayer, and an honest footer. Painted once at sleep time from cached data
 * only - no network, no NTP - using the boot-synced clock (or, failing that,
 * the last-known-time marker on SD, in which case the footer says
 * "time not synced" instead of the "as of" stamp).
 */
namespace PrayerLockScreen {

// Paints and displays the full lock screen (HALF_REFRESH base plus the
// grayscale passes that give the hero its antialiasing). Returns false
// WITHOUT touching the framebuffer when a prerequisite is missing (no usable
// clock, no cached prayer data, no hero image on SD), logging one [PRAYER]
// line with the reason; the caller then falls back to another sleep screen.
bool render(GfxRenderer& renderer);

}  // namespace PrayerLockScreen
