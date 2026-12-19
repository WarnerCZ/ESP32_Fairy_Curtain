#line 1 "C:\\Users\\Ales\\Documents\\PlatformIO\\Projects\\ESP32_Fairy_Curtain-0.1.3\\ESP32_Fairy_Curtain\\debug.cpp"
/**
 * @file    debug.cpp
 * @brief   Log output to the UART connector and the native USB port (see debug.h).
 */
#include "debug.h"

#if DEBUG_ENABLED

#include <Arduino.h>
#include <stdarg.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "soc/soc_caps.h"

// Serial is the UART connector (CDC on boot off). The native USB of the
// ESP32-S3 is then free, so it gets its own port object for the log.
#if DEBUG_USB && SOC_USB_SERIAL_JTAG_SUPPORTED && ARDUINO_USB_MODE && !ARDUINO_USB_CDC_ON_BOOT
  #define LOG_USB 1
#else
  #define LOG_USB 0
#endif

namespace {

#if LOG_USB
HWCDC s_usb;
#endif

SemaphoreHandle_t s_mx = nullptr;
char              s_line[384];          // one formatted line (under s_mx)

void lock()   { if (s_mx && !xPortInIsrContext()) xSemaphoreTake(s_mx, portMAX_DELAY); }
void unlock() { if (s_mx && !xPortInIsrContext()) xSemaphoreGive(s_mx); }

void out(const char* s, size_t n) {
  Serial.write((const uint8_t*)s, n);
#if LOG_USB
  // Zero TX timeout (set in begin): nobody listening = the bytes are dropped,
  // the firmware never waits for the USB host.
  s_usb.write((const uint8_t*)s, n);
#endif
}

}  // namespace

namespace Log {

void begin() {
  s_mx = xSemaphoreCreateMutex();
  Serial.begin(DEBUG_BAUDRATE);
#if LOG_USB
  s_usb.setTxBufferSize(2048);
  s_usb.setTxTimeoutMs(0);
  s_usb.begin();
#endif
  delay(1000);                          // give the Serial Monitor a moment to attach
  out("\r\n", 2);
}

void printf(const char* fmt, ...) {
  lock();
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(s_line, sizeof(s_line), fmt, ap);
  va_end(ap);
  if (n < 0) n = 0;
  if ((size_t)n >= sizeof(s_line)) {    // cut: keep the line end
    n = sizeof(s_line) - 1;
    s_line[n - 1] = '\n';
  }
  out(s_line, (size_t)n);
  unlock();
}

void println(const char* s) {
  if (!s) return;
  lock();
  out(s, strlen(s));
  out("\r\n", 2);
  unlock();
}

int read() {
  if (Serial.available()) return Serial.read();
#if LOG_USB
  if (s_usb.available()) return s_usb.read();
#endif
  return -1;
}

}  // namespace Log

#endif  // DEBUG_ENABLED
