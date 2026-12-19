#line 1 "C:\\Users\\Ales\\Documents\\PlatformIO\\Projects\\ESP32_Fairy_Curtain-0.1.3\\ESP32_Fairy_Curtain\\health.h"
/**
 * @file    health.h
 * @brief   Last line of defence: task watchdog, memory guard, controlled restart.
 *
 * Normal errors (no WiFi, server down, curtain away, bad data) are handled
 * where they happen. This module catches what slips through:
 *   - a watched task (loop, network, Bluetooth) that stops for WDT_TIMEOUT_S
 *     restarts the chip (reset reason "watchdog" in the log after the start)
 *   - internal RAM below HEAP_CRITICAL_B for HEAP_CRITICAL_MIN minutes
 *     restarts the chip in a controlled way; the reason is kept over the
 *     restart and printed at the next start
 *   - an HTTPS request is not started without enough free RAM
 *     (the HTTPS libraries cannot fail gracefully when memory runs out)
 */
#pragma once

#include <stdint.h>

namespace Health {

  /// Watchdog on, loop task watched, previous controlled restart printed.
  /// Call at the end of setup().
  void begin();

  /// Watch the calling task: it must call feed() at least every WDT_TIMEOUT_S.
  void watchThisTask();

  /// The calling task is alive. Does nothing for tasks that are not watched.
  void feed();

  /// Call from loop(): memory check and the periodic heap line in the log.
  void loop();

  /// PSRAM really there and usable? (psramFound() can say yes after a failed
  /// start, e.g. firmware built for OPI PSRAM on a board without any.)
  bool psramUsable();

  /// Is there enough RAM to start an HTTPS request now? Logs (rate limited) when not.
  bool netMemoryOk(const char* tag);

}  // namespace Health
