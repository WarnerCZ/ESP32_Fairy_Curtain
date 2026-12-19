#line 1 "C:\\Users\\Ales\\Documents\\PlatformIO\\Projects\\ESP32_Fairy_Curtain-0.1.3\\ESP32_Fairy_Curtain\\sky_data.cpp"
/**
 * @file    sky_data.cpp
 * @brief   Shared state with a FreeRTOS mutex (see sky_data.h).
 */
#include "sky_data.h"
#include "net.h"
#include "debug.h"
#include "health.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string.h>

namespace {
SkyData::State    s_state;
SemaphoreHandle_t s_mutex = nullptr;
}

namespace SkyData {

bool begin() {
  s_mutex = xSemaphoreCreateMutex();
  if (!s_mutex) {
    DEBUG_LOG("DATA", "ERROR: allocation failed");
    return false;
  }
  if (!Health::psramUsable()) {           // no radar without PSRAM: no grids either
    DEBUG_LOG("DATA", "No PSRAM: no radar buffer");
    return true;
  }
  const uint8_t n = RADAR_FRAMES_MAX;
  s_state.grids = (uint8_t*)Net::allocLarge(n * RadarGrid::BYTES);
  if (!s_state.grids) {
    DEBUG_LOG("DATA", "ERROR: allocation failed");
    return false;
  }
  memset(s_state.grids, 0, n * RadarGrid::BYTES);
  DEBUG_LOG("DATA", "Radar buffer %u B (%u frames)", (unsigned)(n * RadarGrid::BYTES), n);
  return true;
}

State& lock() {
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  return s_state;
}

void unlock() {
  xSemaphoreGive(s_mutex);
}

void publishPlane(bool nearby, const Aircraft& a, uint8_t count,
                  const Aircraft* map, uint8_t mapCount) {
  State& s = lock();
  s.planeValid     = true;
  s.planeNearby    = nearby;
  if (nearby) s.plane = a;
  s.planeCount     = nearby ? count : 0;
  s.planeMapCount  = 0;
  if (map && mapCount) {
    s.planeMapCount = mapCount > ADSB_MAP_MAX ? ADSB_MAP_MAX : mapCount;
    memcpy(s.planeMap, map, s.planeMapCount * sizeof(Aircraft));
  }
  s.planeUpdatedMs = millis();
  unlock();
}

void publishRadar(const uint8_t* grids, uint8_t frames, const RainInfo& rain) {
  if (!s_state.grids) return;
  State& s = lock();
  memcpy(s.grids, grids, frames * RadarGrid::BYTES);
  s.radarFrames = frames;
  s.rain        = rain;
  s.radarVersion++;
  unlock();
}

void publishForecast(const Weather::Forecast& f) {
  State& s = lock();
  s.forecast          = f;
  s.forecastUpdatedMs = millis();
  s.forecastVersion++;
  unlock();
}

}  // namespace SkyData
