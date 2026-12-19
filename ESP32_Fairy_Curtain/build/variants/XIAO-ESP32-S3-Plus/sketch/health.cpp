#line 1 "C:\\Users\\Ales\\Documents\\PlatformIO\\Projects\\ESP32_Fairy_Curtain-0.1.3\\ESP32_Fairy_Curtain\\health.cpp"
/**
 * @file    health.cpp
 * @brief   Task watchdog, memory guard and controlled restart (see health.h).
 */
#include "health.h"
#include "config.h"
#include "debug.h"

#include <Arduino.h>
#include <esp_task_wdt.h>
#include <esp_heap_caps.h>
#include <esp_attr.h>

namespace {

// Kept over a software restart (not over power-off).
constexpr uint32_t CAUSE_MAGIC   = 0x46434852;   // "FCHR"
constexpr uint32_t CAUSE_LOW_RAM = 1;
RTC_NOINIT_ATTR uint32_t s_causeMagic;
RTC_NOINIT_ATTR uint32_t s_cause;
RTC_NOINIT_ATTR uint32_t s_causeValue;

uint32_t s_lowSince   = 0;        // millis() when RAM first went critical, 0 = fine
uint32_t s_lastCheck  = 0;
uint32_t s_lastLog    = 0;
uint32_t s_lastNetLog = 0;

uint32_t internalFree()    { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
uint32_t internalLargest() { return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }

void logHeap(const char* what) {
  DEBUG_LOG("HLTH", "%s: RAM free %lu B (largest %lu B, lowest ever %lu B), PSRAM free %lu B",
            what, (unsigned long)internalFree(), (unsigned long)internalLargest(),
            (unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
            (unsigned long)ESP.getFreePsram());
}

}  // namespace

namespace Health {

void begin() {
  if (s_causeMagic == CAUSE_MAGIC && s_cause == CAUSE_LOW_RAM) {
    DEBUG_LOG("HLTH", "Previous restart: low memory (%lu B free)", (unsigned long)s_causeValue);
  }
  s_causeMagic = 0;
  s_cause      = 0;

  // The core starts the task watchdog with a few seconds; give it room for
  // slow HTTPS requests and Bluetooth uploads, and let it restart the chip.
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms     = WDT_TIMEOUT_S * 1000UL;
  cfg.idle_core_mask = (1U << 0);                  // idle task of core 0, as the core does
  cfg.trigger_panic  = true;
  esp_err_t err = esp_task_wdt_reconfigure(&cfg);
  if (err == ESP_ERR_INVALID_STATE) err = esp_task_wdt_init(&cfg);   // not started yet
  if (err != ESP_OK) {
    DEBUG_LOG("HLTH", "ERROR: watchdog set-up failed (%d)", (int)err);
    return;
  }
  enableLoopWDT();                                 // the core feeds it before every loop()
  DEBUG_LOG("HLTH", "Watchdog %u s on", (unsigned)WDT_TIMEOUT_S);
  logHeap("Start");
  s_lastLog = millis();
}

void watchThisTask() {
  const esp_err_t err = esp_task_wdt_add(nullptr);
  if (err != ESP_OK) DEBUG_LOG("HLTH", "Watchdog: task %s not added (%d)", pcTaskGetName(nullptr), (int)err);
}

void feed() {
  if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
}

void loop() {
  const uint32_t now = millis();
  if (now - s_lastCheck < 10000) return;
  s_lastCheck = now;

  const uint32_t freeB = internalFree();
  if (freeB < HEAP_CRITICAL_B) {
    if (!s_lowSince) {
      s_lowSince = now ? now : 1;
      logHeap("RAM critically low");
    } else if (now - s_lowSince >= HEAP_CRITICAL_MIN * 60000UL) {
      logHeap("RAM low for too long, restarting");
      s_causeMagic = CAUSE_MAGIC;
      s_cause      = CAUSE_LOW_RAM;
      s_causeValue = freeB;
      delay(200);                                  // let the log line out
      ESP.restart();
    }
  } else if (s_lowSince) {
    s_lowSince = 0;
    logHeap("RAM back to normal");
  }

  if (now - s_lastLog >= HEAP_LOG_PERIOD_MS) {
    s_lastLog = now;
    logHeap("Heap");
  }
}

bool psramUsable() {
  return ESP.getPsramSize() > 0 && heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
}

bool netMemoryOk(const char* tag) {
  const uint32_t freeB = internalFree();
  // With PSRAM the big TLS buffers can go there, so only the internal free
  // RAM matters; without it everything (~40 kB in pieces, the biggest the
  // ~17 kB receive buffer) must come from internal RAM.
  const bool ok = psramUsable()
                ? freeB >= NET_MIN_FREE_B
                : (freeB >= NET_MIN_FREE_NOPSRAM_B && internalLargest() >= NET_MIN_BLOCK_B);
  if (!ok && millis() - s_lastNetLog >= 60000) {
    s_lastNetLog = millis();
    DEBUG_LOG("HLTH", "%s: not enough RAM for HTTPS (free %lu B, largest %lu B), skipped",
              tag, (unsigned long)freeB, (unsigned long)internalLargest());
  }
  return ok;
}

}  // namespace Health
