#line 1 "C:\\Users\\Ales\\Documents\\PlatformIO\\Projects\\ESP32_Fairy_Curtain-0.1.3\\ESP32_Fairy_Curtain\\debug.h"
/**
 * @file    debug.h
 * @brief   Debug log for the Serial Monitor, controlled by DEBUG_ENABLED.
 *
 * Usage:
 *   DEBUG_BEGIN();                                   // once, in setup()
 *   DEBUG_LOG("DISP", "Brightness set to %u", 80);   // printf-style
 *
 * Output format:
 *   [   12345] [DISP] Brightness set to 80
 *    ^ millis()  ^ module tag
 *
 * Every line goes to the UART connector (Serial) and, with DEBUG_USB on an
 * ESP32-S3, also to the native USB port. A line is formatted once and written
 * whole, so lines from different tasks do not mix. When no computer listens
 * on the native USB the line is dropped there without waiting.
 *
 * When DEBUG_ENABLED is 0, every macro expands to nothing, so the debug
 * strings are not even stored in flash.
 */
#pragma once

#include "config.h"

#if DEBUG_ENABLED

  namespace Log {
    /// Start the UART (and native USB) output.
    void begin();
    /// printf-style output to all ports.
    void printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
    /// One raw line (adds the newline).
    void println(const char* s);
    /// Next console key from UART or native USB, -1 when there is none.
    int  read();
  }

  #define DEBUG_BEGIN()  Log::begin()

  // Tagged, timestamped log line (adds newline automatically).
  #define DEBUG_LOG(tag, fmt, ...)                                       \
    Log::printf("[%8lu] [%-4s] " fmt "\n", (unsigned long)millis(), tag, ##__VA_ARGS__)

  // Raw line for special cases (help table, separators).
  #define DEBUG_PRINTLN(s)  Log::println((const char*)(s))

#else

  #define DEBUG_BEGIN()             do {} while (0)
  #define DEBUG_LOG(tag, fmt, ...)  do {} while (0)
  #define DEBUG_PRINTLN(s)          do {} while (0)

#endif
