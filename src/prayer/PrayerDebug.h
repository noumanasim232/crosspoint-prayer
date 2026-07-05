#pragma once

/**
 * Temporary Phase 2 debug trigger: runs the whole prayer data pipeline once
 * (saved-credentials WiFi -> NTP -> month cache -> schedule) and prints a
 * serial report, every line tagged [PRAYER].
 *
 * Compiled only with -DPRAYER_DEBUG_PIPELINE (add it in the gitignored
 * platformio.local.ini); the call site in main.cpp is guarded the same way,
 * so normal builds carry none of this.
 */
namespace PrayerDebug {

// Blocking one-shot; called at the end of setup() when the flag is defined.
void runOnce();

}  // namespace PrayerDebug
