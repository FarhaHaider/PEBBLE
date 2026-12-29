// =====================================================
// WEATHER — from Open-Meteo (free, no account / API key)
//
// Fetched during the short WiFi sessions (every WEATHER_EVERY_MIN).
// The download runs on the ESP32's second core so the face never freezes.
// Settings (location, °C/°F, how often) are at the top of pebble.
// =====================================================

enum WeatherKind { WX_CLEAR, WX_PARTLY, WX_CLOUDY, WX_FOG, WX_DRIZZLE, WX_RAIN, WX_SNOW, WX_STORM };

struct WeatherData {
  float temp, hi, lo;
  float feels;         // "feels like" temperature (wind, humidity)
  int   code;          // WMO weather code
  bool  isDay;
  bool  valid;
  unsigned long fetchedAt;
};

WeatherData wx = {};
volatile bool wxRunning  = false;
volatile bool wxFinished = false;
volatile bool wxOk       = false;

const uint16_t COL_CLOUD      = lgfx::color565(215, 222, 240);
const uint16_t COL_CLOUD_DARK = lgfx::color565(120, 125, 155);
const uint16_t COL_MOON       = lgfx::color565(245, 232, 170);
const uint16_t COL_LENS       = lgfx::color565( 30,  32,  48);
const uint16_t COL_FRAME      = lgfx::color565(255, 140, 190);


// ---------- Reading the reply ----------

// Finds  "key":<number>  (or "key":[<number>) after position `from`
bool jsonNumber(const String &s, int from, const char *key, float &out) {
  if (from < 0) return false;
  int k = s.indexOf(key, from);
  if (k < 0) return false;
  k += strlen(key);
  while (k < (int)s.length() && (s[k] == ' ' || s[k] == '[')) k++;
  if (k >= (int)s.length() || !(isdigit(s[k]) || s[k] == '-')) return false;
  out = s.substring(k, k + 12).toFloat();
  return true;
}

// (only plain types in the arguments, so Arduino's auto-generated
//  declarations never need to know about WeatherData)
bool parseWeather(const String &body, float &temp, float &feels, float &hi, float &lo, float &code, float &isDay) {
  int cur   = body.indexOf("\"current\":{");
  int daily = body.indexOf("\"daily\":{");
  return jsonNumber(body, cur,   "\"temperature_2m\":",     temp)
      && jsonNumber(body, cur,   "\"apparent_temperature\":", feels)
      && jsonNumber(body, cur,   "\"weather_code\":",       code)
      && jsonNumber(body, cur,   "\"is_day\":",             isDay)
      && jsonNumber(body, daily, "\"temperature_2m_max\":", hi)
      && jsonNumber(body, daily, "\"temperature_2m_min\":", lo);
}


// ---------- Downloading (runs on the other core) ----------

void weatherTask(void *arg) {
  char url[300];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,apparent_temperature,weather_code,is_day"
           "&daily=temperature_2m_max,temperature_2m_min"
           "&timezone=auto&forecast_days=1%s",
           (double)WEATHER_LAT, (double)WEATHER_LON,
           TEMP_FAHRENHEIT ? "&temperature_unit=fahrenheit" : "");

  WeatherData d = {};
  bool ok = false;
  HTTPClient http;
  http.setTimeout(8000);
  if (http.begin(url)) {
    int status = http.GET();
    if (status == 200) {
      float code = 0, isDay = 0;
      ok = parseWeather(http.getString(), d.temp, d.feels, d.hi, d.lo, code, isDay);
      d.code  = (int)code;
      d.isDay = isDay > 0.5f;
    }
    else Serial.printf("Weather: HTTP error %d\n", status);
    http.end();
  }

  if (ok) {
    d.valid = true;
    d.fetchedAt = millis();
    wx = d;
    Serial.printf("Weather: %.1f (feels like %.1f, high %.1f, low %.1f), code %d, %s\n",
                  d.temp, d.feels, d.hi, d.lo, d.code, d.isDay ? "day" : "night");
  } else {
    Serial.println("Weather: couldn't read the forecast");
  }

  wxOk = ok;
  wxFinished = true;
  wxRunning = false;
  vTaskDelete(NULL);
}

// Called by the WiFi code once connected
void weatherStartFetch() {
  if (wxRunning) return;
  wxRunning = true;
  wxFinished = false;
  wxOk = false;
  xTaskCreatePinnedToCore(weatherTask, "weather", 8192, NULL, 1, NULL, 0);
}

void weatherResetFetch()     { wxFinished = false; wxOk = false; }
bool weatherFetchRunning()   { return wxRunning; }
bool weatherFetchFinished()  { return wxFinished; }
bool weatherLastOk()         { return wxOk; }


// ---------- Making sense of it ----------

// Data is "fresh" for 3 hours (if WiFi is down for long, stop showing old weather)
bool weatherValid() { return wx.valid && millis() - wx.fetchedAt < 3UL * 3600 * 1000; }

int weatherKind() {
  int c = wx.code;
  if (c == 0)                         return WX_CLEAR;
  if (c == 1 || c == 2)               return WX_PARTLY;
  if (c == 3)                         return WX_CLOUDY;
  if (c == 45 || c == 48)             return WX_FOG;
  if (c >= 51 && c <= 57)             return WX_DRIZZLE;
  if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return WX_RAIN;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86)   return WX_SNOW;
  if (c >= 95)                        return WX_STORM;
  return WX_CLOUDY;
}

const char *weatherLabel() {
  switch (weatherKind()) {
    case WX_CLEAR:   return wx.isDay ? "Sunny" : "Clear";
    case WX_PARTLY:  return wx.isDay ? "Partly sunny" : "Partly cloudy";
    case WX_CLOUDY:  return "Cloudy";
    case WX_FOG:     return "Foggy";
    case WX_DRIZZLE: return "Drizzle";
    case WX_RAIN:    return "Rainy";
    case WX_SNOW:    return "Snowy";
    default:         return "Stormy";
  }
}

// For the voice (the sound tab can't see `wx` directly)
int weatherTempRounded()  { return (int)lroundf(wx.temp); }
int weatherFeelsRounded() { return (int)lroundf(wx.feels); }
int weatherLabelClip() {
  switch (weatherKind()) {
    case WX_CLEAR:   return wx.isDay ? V_SUNNY : V_CLEAR;
    case WX_PARTLY:  return wx.isDay ? V_PARTLY_SUNNY : V_PARTLY_CLOUDY;
    case WX_CLOUDY:  return V_CLOUDY;
    case WX_FOG:     return V_FOGGY;
    case WX_DRIZZLE: return V_DRIZZLY;
    case WX_RAIN:    return V_RAINY;
    case WX_SNOW:    return V_SNOWY;
    default:         return V_STORMY;
  }
}

float weatherTempC() { return TEMP_FAHRENHEIT ? (wx.temp - 32) * 5 / 9 : wx.temp; }
bool weatherIsCold()  { return weatherValid() && weatherTempC() <= 0; }
bool weatherIsHot()   { return weatherValid() && weatherTempC() >= 28; }
bool weatherSunglasses() {
  int k = weatherKind();
  return weatherValid() && wx.isDay && (k == WX_CLEAR || k == WX_PARTLY);
}

// Pebble's comment at the bottom of the weather screen
const char *weatherComment() {
  int k = weatherKind();
  if (k == WX_STORM)                    return "Stay inside, eek!";
  if (k == WX_RAIN || k == WX_DRIZZLE)  return "Take an umbrella!";
  if (k == WX_SNOW)                     return "Snow day! Bundle up";
  if (weatherTempC() <= 0)              return "Brrr! Wear a coat";
  if (weatherTempC() >= 28)             return "Hot! Drink water";
  if (k == WX_FOG)                      return "Spooky fog...";
  if (wx.isDay && k == WX_CLEAR)        return "Sunglasses on!";
  if (!wx.isDay)                        return "Cozy night in";
  return "Nice day!";
}


// ---------- Drawing ----------

void drawCloud(float x, float y, float s, uint16_t col) {
  face.fillSmoothCircle(x - s * 0.6f, y,            s * 0.55f, col);
  face.fillSmoothCircle(x,            y - s * 0.35f, s * 0.75f, col);
  face.fillSmoothCircle(x + s * 0.65f, y,           s * 0.5f,  col);
  face.fillSmoothRoundRect((int)(x - s * 1.1f), (int)y, (int)(s * 2.2f), (int)(s * 0.6f), (int)(s * 0.3f), col);
}

void drawMoon(float x, float y, float r) {
  face.fillSmoothCircle(x, y, r, COL_MOON);
  face.fillSmoothCircle(x + r * 0.45f, y - r * 0.3f, r * 0.85f, COL_BG);
}

// Weather icon, (x, y) = centre, s = size
void drawWeatherIcon(float x, float y, float s, unsigned long now) {
  float t = now / 1000.0f;
  int k = weatherKind();

  switch (k) {
    case WX_CLEAR:
      if (wx.isDay) drawSun(x, y, s * 0.6f, t);
      else          drawMoon(x, y, s * 0.7f);
      break;

    case WX_PARTLY:
      if (wx.isDay) drawSun(x - s * 0.35f, y - s * 0.35f, s * 0.45f, t);
      else          drawMoon(x - s * 0.35f, y - s * 0.35f, s * 0.5f);
      drawCloud(x + s * 0.15f, y + s * 0.15f, s * 0.7f, COL_CLOUD);
      break;

    case WX_CLOUDY:
      drawCloud(x - s * 0.3f, y - s * 0.25f, s * 0.55f, COL_CLOUD_DARK);
      drawCloud(x + s * 0.1f, y + s * 0.1f,  s * 0.75f, COL_CLOUD);
      break;

    case WX_FOG:
      for (int i = 0; i < 3; i++) {
        float dx = sinf(t * 1.5f + i) * s * 0.15f;
        face.drawWideLine(x - s * 0.8f + dx, y - s * 0.4f + i * s * 0.4f,
                          x + s * 0.8f + dx, y - s * 0.4f + i * s * 0.4f, s * 0.08f, COL_CLOUD);
      }
      break;

    case WX_DRIZZLE:
    case WX_RAIN:
    case WX_STORM: {
      drawCloud(x, y - s * 0.3f, s * 0.75f, k == WX_STORM ? COL_CLOUD_DARK : COL_CLOUD);
      int drops = (k == WX_DRIZZLE) ? 2 : 3;
      for (int i = 0; i < drops; i++) {
        float p = fmodf(t * 1.6f + i * 0.37f, 1.0f);
        float dx = x - s * 0.5f + i * s * 0.5f;
        float dy = y + s * 0.25f + p * s * 0.6f;
        face.drawWedgeLine(dx, dy - s * 0.2f, dx, dy, 0.3f, s * 0.08f + 0.8f, COL_WATER);
      }
      if (k == WX_STORM && fmodf(t, 1.5f) < 0.9f) {   // flashing lightning bolt
        face.fillTriangle(x + s * 0.05f, y + s * 0.1f, x - s * 0.25f, y + s * 0.55f, x + s * 0.05f, y + s * 0.5f, COL_SUN);
        face.fillTriangle(x - s * 0.05f, y + s * 0.45f, x + s * 0.25f, y + s * 0.45f, x - s * 0.15f, y + s * 0.95f, COL_SUN);
      }
      break;
    }

    case WX_SNOW:
      drawCloud(x, y - s * 0.3f, s * 0.75f, COL_CLOUD);
      for (int i = 0; i < 3; i++) {
        float p = fmodf(t * 0.6f + i * 0.33f, 1.0f);
        float dx = x - s * 0.5f + i * s * 0.5f + sinf(t * 3 + i) * 2;
        face.fillSmoothCircle(dx, y + s * 0.3f + p * s * 0.6f, max(1.5f, s * 0.08f), COL_SPARKLE);
      }
      break;
  }
}

// Draws e.g. "12°" (number + small ring), centred on cx. Returns the width.
int drawTemp(int value, int cx, int y, const lgfx::IFont *font, int ring, uint16_t col, bool draw = true) {
  char num[8];
  snprintf(num, sizeof(num), "%d", value);
  face.setFont(font);
  face.setTextSize(1);
  int tw = face.textWidth(num);
  int w = tw + ring * 2 + 3;
  if (draw) {
    int x0 = cx - w / 2;
    face.setTextDatum(lgfx::top_left);
    face.setTextColor(col);
    face.drawString(num, x0, y);
    face.fillSmoothCircle(x0 + tw + ring + 2, y + ring + 1, ring, col);
    face.fillSmoothCircle(x0 + tw + ring + 2, y + ring + 1, max(1, ring - 2), COL_BG);
  }
  return w;
}

// Full weather screen (double tap twice)
void drawWeatherCard(unsigned long now, float open, float bob) {
  if (!weatherValid()) {
    drawEye(48, 18 + bob, 12, 16, open);
    drawEye(80, 18 + bob, 12, 16, open);
    drawWrapped(WIFI_ENABLED ? "Checking the weather..." : "Turn on WiFi to see the weather",
                36, 124, COL_MOUTH);
    return;
  }

  drawWeatherIcon(34, 28 + bob * 0.5f, 26, now);
  drawTemp(lroundf(wx.temp), 92, 14, &fonts::FreeSansBold18pt7b, 4, COL_MOUTH);

  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextSize(1);
  face.setTextDatum(lgfx::top_center);
  face.setTextColor(COL_MOUTH);
  face.drawString(weatherLabel(), FACE_CX, 56);

  // "Feels like 3°"
  const char *feelsTxt = "Feels like ";
  face.setFont(&fonts::FreeSansBold9pt7b);
  int pw = face.textWidth(feelsTxt);
  int tw = drawTemp(lroundf(wx.feels), 0, 0, &fonts::FreeSansBold9pt7b, 2, COL_ZZZ, false);
  int fx = FACE_CX - (pw + tw) / 2;
  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextDatum(lgfx::top_left);
  face.setTextColor(COL_ZZZ);
  face.drawString(feelsTxt, fx, 76);
  drawTemp(lroundf(wx.feels), fx + pw + tw / 2, 76, &fonts::FreeSansBold9pt7b, 2, COL_ZZZ);

  char hl[24];
  snprintf(hl, sizeof(hl), "H %d   L %d", (int)lroundf(wx.hi), (int)lroundf(wx.lo));
  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextDatum(lgfx::top_center);
  face.setTextColor(COL_EYE);
  face.drawString(hl, FACE_CX, 96);

  face.setFont(&fonts::Font0);
  face.setTextColor(COL_ZZZ_DIM);
  face.drawString(weatherComment(), FACE_CX, 118);
  face.setTextDatum(lgfx::top_left);
}

// One line for the good-morning card: icon + "12°" + "Sunny"
void drawWeatherMini(int cy) {
  if (!weatherValid()) return;
  const char *label = weatherLabel();
  int tempW = drawTemp(lroundf(wx.temp), 0, 0, &fonts::FreeSansBold9pt7b, 2, COL_EYE, false);
  face.setFont(&fonts::FreeSansBold9pt7b);
  int labelW = face.textWidth(label);
  int iconW = 18, gap = 5;
  int total = iconW + gap + tempW + gap + labelW;
  int x = FACE_CX - total / 2;

  drawWeatherIcon(x + iconW / 2, cy + 6, 12, millis());
  drawTemp(lroundf(wx.temp), x + iconW + gap + tempW / 2, cy, &fonts::FreeSansBold9pt7b, 2, COL_EYE);
  face.setTextDatum(lgfx::top_left);
  face.setTextColor(COL_MOUTH);
  face.drawString(label, x + iconW + gap + tempW + gap, cy);
  face.setFont(&fonts::Font0);
}

// Cute sunglasses over the eyes on sunny days
void drawSunglasses(float lx, float rx, float ey) {
  const int w = 34, h = 24;
  for (int i = 0; i < 2; i++) {
    float cx = i == 0 ? lx : rx;
    face.fillSmoothRoundRect((int)(cx - w / 2 - 2), (int)(ey - h / 2 - 2), w + 4, h + 4, 10, COL_FRAME);
    face.fillSmoothRoundRect((int)(cx - w / 2),     (int)(ey - h / 2),     w,     h,     8,  COL_LENS);
    face.drawWideLine(cx - 9, ey - 2, cx - 3, ey - 8, 1.2f, COL_SPARKLE);   // glare
  }
  face.drawWideLine(lx + w / 2 + 1, ey - 5, rx - w / 2 - 1, ey - 5, 1.5f, COL_FRAME);   // bridge
}

// Little weather touches on the normal face
void drawWeatherExtras(unsigned long now, float rx, float ey) {
  if (!weatherValid()) return;
  float t = now / 1000.0f;
  int k = weatherKind();

  if (k == WX_RAIN || k == WX_DRIZZLE || k == WX_STORM) {
    drawWeatherIcon(112, 16, 14, now);              // tiny rain cloud in the corner
  } else if (k == WX_SNOW) {
    for (int i = 0; i < 7; i++) {                   // snowflakes drifting down
      float p = fmodf(t * 0.15f + i * 0.143f, 1.0f);
      float x = fmodf(i * 37.0f + sinf(t + i) * 4, 128.0f);
      face.fillSmoothCircle(x, p * 128, 1.5f, COL_SPARKLE);
    }
  }

  if (weatherIsHot()) {                             // sweat drop
    drawTear(rx + 15, ey - 12 + sinf(t * 3) * 1.5f);
  }
}
