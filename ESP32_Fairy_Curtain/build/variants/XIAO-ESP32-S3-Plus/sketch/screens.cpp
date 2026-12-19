#line 1 "C:\\Users\\Ales\\Documents\\PlatformIO\\Projects\\ESP32_Fairy_Curtain-0.1.3\\ESP32_Fairy_Curtain\\screens.cpp"
/**
 * @file    screens.cpp
 * @brief   20x20 pictures for the curtain (see screens.h).
 */
#include "screens.h"
#include "radar_map.h"
#include "radar_palette.h"
#include "sun.h"

#include <math.h>
#include <stdio.h>

namespace {

// -----------------------------------------------------------------------------
//  Geometry helpers
// -----------------------------------------------------------------------------
struct P { float x, y; };

// Point inside polygon (even-odd rule, works for concave shapes).
bool inside(const P* poly, int n, float x, float y) {
  bool in = false;
  for (int i = 0, j = n - 1; i < n; j = i++) {
    if (((poly[i].y > y) != (poly[j].y > y)) &&
        (x < (poly[j].x - poly[i].x) * (y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x))
      in = !in;
  }
  return in;
}

// Filled disc, pixel centres at (x + 0.5, y + 0.5).
void disc(Frame& f, float cx, float cy, float r, uint8_t c) {
  for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
    for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
      const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      if (dx * dx + dy * dy <= r * r) f.set(x, y, c);
    }
}

// Aircraft outline, nose up (-y), centred at 0,0, about 19 px long.
// Thin wings and a small tailplane: at 20x20 a thicker shape turns into an
// "X" on diagonal headings (tuned on rendered previews).
const P PLANE[] = {
  { 0.0f, -9.6f}, { 0.9f, -8.3f}, { 1.0f, -3.2f},          // nose, right side
  { 9.2f,  1.4f}, { 9.2f,  2.8f}, { 1.0f,  0.6f},          // right wing
  { 0.9f,  5.4f}, { 3.8f,  7.8f}, { 3.8f,  9.0f},          // right tailplane
  { 0.0f,  8.4f},
  {-3.8f,  9.0f}, {-3.8f,  7.8f}, {-0.9f,  5.4f},          // left tailplane
  {-1.0f,  0.6f}, {-9.2f,  2.8f}, {-9.2f,  1.4f},          // left wing
  {-1.0f, -3.2f}, {-0.9f, -8.3f},
};
constexpr int PLANE_N = sizeof(PLANE) / sizeof(PLANE[0]);

// Draw the outline turned by deg (clockwise, 0 = up). Each pixel is sampled
// at 4x4 points; it is lit when at least 6 of 16 fall inside – thin parts
// (fuselage, tail) stay visible at any angle.
void planeIcon(Frame& f, float deg, uint8_t c) {
  const float a = deg * (float)M_PI / 180.0f;
  const float ca = cosf(a), sa = sinf(a);
  const float cx = CURTAIN_W / 2.0f, cy = CURTAIN_H / 2.0f;
  for (int y = 0; y < CURTAIN_H; y++)
    for (int x = 0; x < CURTAIN_W; x++) {
      int hits = 0;
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
          const float px = x + (sx + 0.5f) / 4.0f - cx;
          const float py = y + (sy + 0.5f) / 4.0f - cy;
          // rotate the sample back into the icon frame (inverse rotation)
          const float ix =  px * ca + py * sa;
          const float iy = -px * sa + py * ca;
          if (inside(PLANE, PLANE_N, ix, iy)) hits++;
        }
      if (hits >= 6) f.set(x, y, c);
    }
}

// WiFi sign (hand-drawn, a computed arc looks ragged at this size), rows 1..9.
void wifiIcon(Frame& f, uint8_t c) {
  static const char* const ROWS[] = {
    "..XXXXXXXX..",
    ".X........X.",
    "X..XXXXXX..X",
    "..X......X..",
    "....XXXX....",
    "...X....X...",
    "............",
    ".....XX.....",
    ".....XX.....",
  };
  for (int y = 0; y < 9; y++)
    for (int x = 0; x < 12; x++)
      if (ROWS[y][x] == 'X') f.set(4 + x, 1 + y, c);
}

void centeredText(Frame& f, int y, const char* s, uint8_t c) {
  const int w = Draw::text3x5Width(s);
  Draw::text3x5(f, (CURTAIN_W - w + 1) / 2, y, s, c);
}

// -----------------------------------------------------------------------------
//  Weather icons, drawn into rows 0..12
// -----------------------------------------------------------------------------
void sunIcon(Frame& f, float cx, float cy, float r, bool rays) {
  disc(f, cx, cy, r, PX_YELLOW);
  if (!rays) return;
  const float d = r + 2.0f;
  for (int i = 0; i < 8; i++) {
    const float a = i * (float)M_PI / 4.0f;
    f.set((int)floorf(cx + d * cosf(a)), (int)floorf(cy + d * sinf(a)), PX_YELLOW);
  }
}

void moon(Frame& f) {
  Frame tmp; tmp.clear();
  disc(tmp, 10.0f, 6.5f, 4.6f, PX_WHITE);
  disc(tmp, 12.4f, 4.6f, 4.0f, PX_OFF);                     // bite out of it
  for (int i = 0; i < CURTAIN_PIXELS; i++) if (tmp.px[i] != PX_OFF) f.px[i] = tmp.px[i];
}

// Cloud with its flat bottom at row baseY.
void cloud(Frame& f, float dx, float baseY, uint8_t c) {
  disc(f, 6.5f + dx, baseY - 2.6f, 2.7f, c);
  disc(f, 10.8f + dx, baseY - 4.2f, 3.8f, c);
  disc(f, 14.6f + dx, baseY - 2.4f, 2.6f, c);
  Draw::fillRect(f, (int)(5 + dx), (int)baseY - 3, 11, 3, c);
}

void drops(Frame& f, int count, uint8_t c, bool dots) {
  // Slanted drops below the cloud, rows 10..12
  static const int8_t XS[] = {5, 9, 13, 7, 11, 15};
  for (int i = 0; i < count && i < 6; i++) {
    const int x = XS[i];
    const int y = (i < 3) ? 10 : 12;
    f.set(x, y, c);
    if (!dots) f.set(x - 1, y + 1, c);
  }
}

void weatherIcon(Frame& f, Weather::Kind k, bool isDay) {
  using K = Weather::Kind;
  switch (k) {
    case K::Clear:
      if (isDay) sunIcon(f, 10.0f, 6.5f, 3.3f, true);
      else       moon(f);
      break;
    case K::PartlyCloudy:
      if (isDay) sunIcon(f, 7.0f, 4.5f, 2.6f, true);
      else       { disc(f, 7.0f, 4.0f, 3.0f, PX_WHITE); disc(f, 8.6f, 2.8f, 2.5f, PX_OFF); }
      cloud(f, 2.0f, 11.0f, PX_WHITE);
      break;
    case K::Cloudy:
      cloud(f, 0.0f, 10.0f, PX_WHITE);
      break;
    case K::Fog:
      for (int y = 2; y <= 10; y += 4) Draw::fillRect(f, 3, y, 14, 1, PX_WHITE);
      for (int y = 4; y <= 8; y += 4)  Draw::fillRect(f, 5, y, 10, 1, PX_WHITE);
      break;
    case K::Drizzle:
      cloud(f, 0.0f, 8.0f, PX_WHITE);
      drops(f, 3, PX_CYAN, true);
      break;
    case K::Rain:
      cloud(f, 0.0f, 8.0f, PX_WHITE);
      drops(f, 6, PX_BLUE, false);
      break;
    case K::Snow:
      cloud(f, 0.0f, 8.0f, PX_WHITE);
      drops(f, 6, PX_WHITE, true);
      break;
    case K::Storm: {
      cloud(f, 0.0f, 8.0f, PX_WHITE);
      static const int8_t BOLT[][2] = {{11, 8}, {10, 9}, {9, 10}, {10, 10}, {11, 10}, {10, 11}, {9, 12}};
      for (auto& p : BOLT) f.set(p[0], p[1], PX_YELLOW);
      drops(f, 2, PX_BLUE, false);
      break;
    }
  }
}

}  // namespace

namespace Screens {

uint8_t tempColor(float c) {
  if (c < -10) return PX_PURPLE;
  if (c < 0)   return PX_BLUE;
  if (c < 10)  return PX_CYAN;
  if (c < 20)  return PX_GREEN;
  if (c < 25)  return PX_YELLOW;
  if (c < 30)  return PX_ORANGE;
  return PX_RED;
}

uint8_t altitudeColor(float m) {
  if (m < 1000) return PX_RED;
  if (m < 3000) return PX_ORANGE;
  if (m < 6000) return PX_YELLOW;
  if (m < 9000) return PX_GREEN;
  return PX_CYAN;
}

void clock(Frame& f, const struct tm* t, const Settings::Values& cfg) {
  f.clear();
  const uint8_t c = cfg.clockColor;
  const int y = cfg.clockDate ? 3 : 6;
  char hm[5];
  if (t) snprintf(hm, sizeof(hm), "%02d%02d", t->tm_hour, t->tm_min);
  else   snprintf(hm, sizeof(hm), "----");
  // 3 + 1 + 3 | 1 colon 2 1 | 3 + 1 + 3 = 18 px, one free column on each side
  Draw::digit3x7(f, 1,  y, hm[0], c);
  Draw::digit3x7(f, 5,  y, hm[1], c);
  Draw::digit3x7(f, 12, y, hm[2], c);
  Draw::digit3x7(f, 16, y, hm[3], c);
  Draw::fillRect(f, 9, y + 2, 2, 1, c);
  Draw::fillRect(f, 9, y + 4, 2, 1, c);
  if (cfg.clockDate && t) {
    char d[8];
    snprintf(d, sizeof(d), "%d.%d", t->tm_mday, t->tm_mon + 1);
    centeredText(f, 13, d, cfg.dateColor);
  }
}

void plane(Frame& f, const Aircraft* map, uint8_t mapCount,
           const Settings::Values& cfg) {
  f.clear();
  f.set(CURTAIN_W / 2, CURTAIN_H / 2, PX_WHITE);  // Prague

  const float radiusKm = cfg.planeRadiusKm > 0 ? (float)cfg.planeRadiusKm : 40.0f;
  const float mapScale = (CURTAIN_W / 2 - 1.0f) / radiusKm;

  for (uint8_t i = 0; i < mapCount; i++) {
    const Aircraft& a = map[i];
    const float dxKm = sinf(a.bearingDeg * M_PI / 180.0f) * a.distKm;
    const float dyKm = cosf(a.bearingDeg * M_PI / 180.0f) * a.distKm;
    int cx = (int)lroundf(CURTAIN_W / 2.0f + dxKm * mapScale);
    int cy = (int)lroundf(CURTAIN_H / 2.0f - dyKm * mapScale);

    if (cx < 0 || cx >= CURTAIN_W || cy < 0 || cy >= CURTAIN_H) continue;

    const uint8_t c = cfg.planeColorAlt ? altitudeColor(a.altM) : cfg.planeColor;

    if (cfg.planeTrail && a.hasTrack) {
      const float trailDeg = a.trackDeg + 180.0f;
      const float tx = cx + sinf(trailDeg * M_PI / 180.0f) * 2.2f;
      const float ty = cy - cosf(trailDeg * M_PI / 180.0f) * 2.2f;
      f.set((int)lroundf(tx), (int)lroundf(ty), c);
    }

    // A 2x2 mark, top-left aligned and clamped to the 20x20 raster.
    const int x0 = cx > CURTAIN_W - 2 ? CURTAIN_W - 2 : (cx < 1 ? 0 : cx - 1);
    const int y0 = cy > CURTAIN_H - 2 ? CURTAIN_H - 2 : (cy < 1 ? 0 : cy - 1);
    Draw::fillRect(f, x0, y0, 2, 2, c);
  }
}

void forecast(Frame& f, const Weather::Forecast* fc) {
  f.clear();
  if (!fc) {
    centeredText(f, 7, "--", PX_WHITE);
    return;
  }
  weatherIcon(f, Weather::kind(fc->code), fc->isDay);
  char buf[8];
  const int t = (int)lroundf(fc->temp);
  snprintf(buf, sizeof(buf), "%d*", t);
  centeredText(f, 15, buf, tempColor(fc->temp));
}

void radar(Frame& f, const uint8_t* grid, const Settings::Values& cfg) {
  f.clear();
  float hx, hy;
  RadarMap::projectF((float)cfg.homeLat, (float)cfg.homeLon, &hx, &hy);
  const int ox = (int)floorf(hx) - CURTAIN_W / 2;
  const int oy = (int)floorf(hy) - CURTAIN_H / 2;
  for (int y = 0; y < CURTAIN_H; y++)
    for (int x = 0; x < CURTAIN_W; x++) {
      const int gx = ox + x, gy = oy + y;
      if (cfg.radarBorder && RadarMap::at(gx, gy) == '#') f.set(x, y, PX_PINK);
      if (!grid || gx < 0 || gy < 0 || gx >= RadarMap::WIDTH || gy >= RadarMap::HEIGHT) continue;
      const uint8_t level = RadarGrid::get(grid, gx, gy);
      if (!level) continue;
      const uint8_t* rgb = RadarPalette::RGB[(level > RadarPalette::LEVELS ? RadarPalette::LEVELS : level) - 1];
      f.set(x, y, Draw::fromRgb(rgb[0], rgb[1], rgb[2]));
    }
  f.set(CURTAIN_W / 2, CURTAIN_H / 2, PX_WHITE);    // home
}

void sun(Frame& f, const struct tm* local, const Settings::Values& cfg) {
  f.clear();

  if (cfg.sunBackground)
    for (int y = CURTAIN_H - 3; y < CURTAIN_H; y++)
      for (int x = 0; x < CURTAIN_W; x++) f.set(x, y, PX_BLUE);

  if (cfg.sunHorizon)
    for (int x = 0; x < CURTAIN_W; x++) f.set(x, 16, PX_CYAN);

  if (cfg.sunCurve) {
    for (int x = 1; x <= CURTAIN_W - 2; x++) {
      const float p = (float)(x - 1) / (float)(CURTAIN_W - 3);
      const int y = 16 - (int)lroundf(sinf(p * (float)M_PI) * 12.0f);
      f.set(x, y, PX_YELLOW);
    }
  }

  if (!local) return;

  time_t now_t = time(nullptr);
  struct tm utc;
  gmtime_r(&now_t, &utc);
  int offset = (local->tm_hour * 60 + local->tm_min) -
               (utc.tm_hour * 60 + utc.tm_min);
  if (local->tm_yday != utc.tm_yday)
    offset += (local->tm_yday > utc.tm_yday || local->tm_yday == 0) ? 1440 : -1440;
  if (offset > 900) offset -= 1440;
  if (offset < -900) offset += 1440;

  int rise, set;
  if (!Sun::times(local->tm_year + 1900, local->tm_mon + 1, local->tm_mday,
                   cfg.homeLat, cfg.homeLon, offset, &rise, &set))
    return;

  const int now = local->tm_hour * 60 + local->tm_min;
  if (now < rise || now > set) return;

  const float p = (set > rise) ? (float)(now - rise) / (float)(set - rise) : 0.5f;
  const int cx = 1 + (int)lroundf(p * (CURTAIN_W - 3));
  const int cy = 16 - (int)lroundf(sinf(p * (float)M_PI) * 12.0f);
  sunIcon(f, (float)cx, (float)cy, 1.8f, true);
}

void moon(Frame& f, const struct tm* local, const Settings::Values& cfg) {
  f.clear();

  if (cfg.moonHorizon)
    for (int x = 0; x < CURTAIN_W; x++) f.set(x, 16, PX_CYAN);

  if (cfg.moonStars) {
    static const int8_t STARS[][2] = {
      {2, 3}, {6, 7}, {14, 3}, {17, 8}, {4, 12}, {16, 13},
      {8, 2}, {12, 5}, {19, 11}, {1, 14}, {15, 7}
    };
    for (const int8_t* p : STARS) f.set(p[0], p[1], PX_YELLOW);
  }

  if (!local) return;

  int y = local->tm_year + 1900;
  int m = local->tm_mon + 1;
  const int d = local->tm_mday;
  int hour = local->tm_hour;
  int minute = local->tm_min;

  int yy = y;
  int mm = m;
  if (mm <= 2) { yy--; mm += 12; }
  const int A = yy / 100;
  const int B = 2 - A + A / 4;
  const double jd = (double)((int)(365.25 * (yy + 4716)) +
                              (int)(30.6001 * (mm + 1)) + d + B - 1524) +
                    (hour * 60.0 + minute) / 1440.0 - 0.5;

  const double synodic = 29.53058867;
  double phase = fmod((jd - 2451550.1) / synodic, 1.0);
  if (phase < 0) phase += 1.0;

  const float cx = 10.0f, cy = 9.0f, r = 5.8f;

  if (cfg.moonFullDisc)
    disc(f, cx, cy, r, PX_CYAN);

  for (int py = (int)(cy - r - 1); py <= (int)(cy + r + 1); py++)
    for (int px = (int)(cx - r - 1); px <= (int)(cx + r + 1); px++) {
      const float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
      if (dx * dx + dy * dy > r * r) continue;

      bool lit = false;
      if (phase <= 0.5f)
        lit = dx >= r - 2.0f * r * (float)phase;
      else
        lit = dx <= r - 2.0f * r * ((float)phase - 0.5f);

      if (lit) f.set(px, py, PX_WHITE);
      else if (!cfg.moonFullDisc) f.set(px, py, PX_OFF);
    }
}

void setupAp(Frame& f) {
  f.clear();
  wifiIcon(f, PX_BLUE);
  centeredText(f, 13, "AP", PX_WHITE);
}

void connecting(Frame& f) {
  f.clear();
  wifiIcon(f, PX_YELLOW);
  centeredText(f, 13, "...", PX_YELLOW);
}

void connected(Frame& f) {
  f.clear();
  wifiIcon(f, PX_GREEN);
  centeredText(f, 13, "OK", PX_GREEN);
}

void test(Frame& f) {
  f.clear();
  for (int x = 0; x < CURTAIN_W; x++) {
    const uint8_t c = (uint8_t)(x * 9);         // 0..171: the whole hue circle
    for (int y = 1; y < CURTAIN_H - 1; y++) f.set(x, y, c);
  }
  for (int x = 0; x < CURTAIN_W; x++) { f.set(x, 0, PX_WHITE); f.set(x, CURTAIN_H - 1, PX_WHITE); }
}

}  // namespace Screens
