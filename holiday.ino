// =====================================================
// HOLIDAY LOOKS
//
//   December         Santa hat
//   January 1        fireworks behind the face
//   October 25–31    pumpkin face (instead of the normal face)
//   Eid (3 days)     crescent moon and stars
//   your birthday    cake with a flickering candle
//
// On the day itself, your first touch gets a greeting card, a tune and
// "Happy New Year!", "Happy Halloween!", "Eid Mubarak!" or "Happy birthday!"
//
// Pebble knows the date from the internet clock, so it needs WiFi.
// Settings (and HOLIDAY_TEST, to try them now) are at the top of pebble.
// =====================================================

enum Holiday { HOL_NONE, HOL_NEW_YEAR, HOL_HALLOWEEN, HOL_EID, HOL_BIRTHDAY };

// First day of Eid al-Fitr and Eid al-Adha (year month day). These are calculated;
// with moon sighting it can be a day off, so change a date if yours is different.
const long EID_DATES[] = {
  20270309, 20270516,   20280226, 20280505,   20290214, 20290424,   20300204, 20300413,
  20310124, 20310402,   20320114, 20320322,   20330103, 20330312,   20331223, 20340301,
  20341212, 20350219,   20351201, 20360208,   20361119
};
const int EID_DAYS = 3;

const uint16_t COL_HAT        = lgfx::color565(225,  45,  65);
const uint16_t COL_HAT_DIM    = lgfx::color565( 80,  25,  40);   // while Pebble is asleep
const uint16_t COL_TRIM_DIM   = lgfx::color565( 85,  88, 110);
const uint16_t COL_PUMPKIN    = lgfx::color565(255, 135,  35);
const uint16_t COL_PUMPKIN_2  = lgfx::color565(235, 110,  25);
const uint16_t COL_PUMPKIN_3  = lgfx::color565(200,  85,  20);
const uint16_t COL_STEM       = lgfx::color565( 95, 160,  70);
const uint16_t COL_GLOW       = lgfx::color565(255, 235, 130);
const uint16_t COL_GOLD       = lgfx::color565(250, 215, 110);
const uint16_t COL_MINT       = lgfx::color565(130, 245, 180);
const uint16_t COL_SPONGE     = lgfx::color565(240, 195, 130);

bool holidayGreetedNow = false;      // only used by HOLIDAY_TEST


// ---------- Which day is it? ----------

int holidayToday() {
  if (HOLIDAY_TEST) return HOLIDAY_TEST;
  struct tm t;
  if (!cfgHolidays || !nowTm(t)) return HOL_NONE;
  int month = t.tm_mon + 1, day = t.tm_mday;

  if (month == cfgBdayMonth && day == cfgBdayDay) return HOL_BIRTHDAY;
  if (month == 1 && day == 1)                         return HOL_NEW_YEAR;
  if (month == 10 && day >= 25)                       return HOL_HALLOWEEN;

  t.tm_hour = 12; t.tm_min = t.tm_sec = 0; t.tm_isdst = -1;
  time_t noon = mktime(&t);
  for (long d : EID_DATES) {
    struct tm e = {};
    e.tm_year = d / 10000 - 1900;
    e.tm_mon  = d / 100 % 100 - 1;
    e.tm_mday = d % 100;
    e.tm_hour = 12;
    e.tm_isdst = -1;
    long days = lround(difftime(noon, mktime(&e)) / 86400.0);
    if (days >= 0 && days < EID_DAYS) return HOL_EID;
  }
  return HOL_NONE;
}

// First touch of the day on a holiday
bool holidayShouldGreet() {
  int h = holidayToday();
  if (h == HOL_NONE) return false;
  if (HOLIDAY_TEST) return !holidayGreetedNow;
  struct tm t;
  if (!nowTm(t)) return false;
  if (h == HOL_HALLOWEEN && t.tm_mday != 31) return false;    // pumpkin all week, greeting on the 31st
  return prefs.getInt("holiDay", 0) != dayKey(t);
}

void holidayMarkGreeted() {
  holidayGreetedNow = true;
  struct tm t;
  if (!HOLIDAY_TEST && nowTm(t)) prefs.putInt("holiDay", dayKey(t));
}

unsigned long holidayCardMs() { return holidayToday() == HOL_BIRTHDAY ? 12000 : 8000; }   // the birthday song is longer

const char *holidayText() {
  switch (holidayToday()) {
    case HOL_NEW_YEAR:  return "Happy New Year!";
    case HOL_HALLOWEEN: return "Happy Halloween!";
    case HOL_EID:       return "Eid Mubarak!";
    default:            return "Happy Birthday!";
  }
}

int holidaySound() {
  switch (holidayToday()) {
    case HOL_NEW_YEAR:  return SND_FIREWORK;
    case HOL_HALLOWEEN: return SND_SPOOKY;
    case HOL_EID:       return SND_EID;
    default:            return SND_BIRTHDAY;
  }
}

int holidayClip() {
  switch (holidayToday()) {
    case HOL_NEW_YEAR:  return V_NEW_YEAR;
    case HOL_HALLOWEEN: return V_HALLOWEEN;
    case HOL_EID:       return V_EID;
    default:            return V_BIRTHDAY;
  }
}


// ---------- Santa hat ----------

bool santaHatOn() {
  if (!SANTA_HAT) return false;
  if (SANTA_HAT_ALWAYS) return true;
  struct tm t;
  return cfgHolidays && nowTm(t) && t.tm_mon == 11;    // months count from 0, so 11 = December
}

// cx = middle of the face, dy = how far the head has moved up or down
void drawSantaHat(float cx, float dy, bool dim) {
  if (!santaHatOn()) return;
  uint16_t red  = dim ? COL_HAT_DIM  : COL_HAT;
  uint16_t trim = dim ? COL_TRIM_DIM : COL_SPARKLE;
  float y = 29 + dy;                    // where the hat meets the trim

  // hat, with the tip flopping over to the left
  face.fillTriangle(cx - 20, y, cx + 20, y, cx + 6, y - 19, red);
  face.fillTriangle(cx - 20, y, cx + 6, y - 19, cx - 8, y - 16, red);
  face.drawWideLine(cx - 18, y, cx + 6, y - 19, 1.5f, red);       // hides the seam
  face.drawWideLine(cx + 20, y, cx + 6, y - 19, 1.5f, red);       // smooth edges
  face.drawWideLine(cx - 20, y, cx - 8, y - 16, 1.5f, red);
  face.drawWedgeLine(cx + 3, y - 18, cx - 26, y - 11, 4.0f, 2.0f, red);
  face.fillSmoothCircle(cx - 28, y - 9, 4.5f, trim);              // pompom
  face.fillSmoothRoundRect((int)cx - 25, (int)y - 3, 50, 8, 4, trim);
}


// ---------- New Year fireworks ----------

void drawFireworks(unsigned long now) {
  const uint16_t cols[] = { COL_HEART, COL_SUN, COL_EYE, COL_ZZZ, COL_MINT };
  for (int i = 0; i < 4; i++) {
    unsigned long tt = now + i * 465;
    float p = (tt % 1860) / 1860.0f;
    int n = tt / 1860 + i * 7;                      // a new place and colour each time
    float x = 16 + (n * 37) % 97, y = 14 + (n * 23) % 34;
    uint16_t col = cols[n % 5];

    if (p < 0.3f) {                                 // rocket going up
      float q = p / 0.3f, ry = 128 + (y - 128) * q;
      face.drawWedgeLine(x, ry + 9, x, ry, 0.3f, 1.4f, COL_GLOW);
    } else {                                        // boom!
      float q = (p - 0.3f) / 0.7f;
      float r = 26 * (1 - (1 - q) * (1 - q));       // fast at first, then slower
      float dot = 2.8f * (1 - q * q);
      if (dot < 0.4f) continue;
      for (int k = 0; k < 10; k++) {
        float a = k * 2 * PI / 10;
        float dx = cosf(a) * r, dy = sinf(a) * r, fall = q * q * 8;
        face.fillSmoothCircle(x + dx, y + dy + fall, dot, col);
        if (k % 2) face.fillSmoothCircle(x + dx * 0.5f, y + dy * 0.5f + fall, dot * 0.7f, COL_GLOW);
      }
    }
  }
}


// ---------- Halloween pumpkin ----------

bool holidayPumpkin() { return holidayToday() == HOL_HALLOWEEN; }

// k = size (1 = fills the screen). The eyes blink.
void drawPumpkin(float cx, float cy, float k, float open) {
  const float hw[] = { 56, 42, 22 }, hh[] = { 38, 43, 45 };       // ribs, from the outside in
  const uint16_t cols[] = { COL_PUMPKIN_3, COL_PUMPKIN_2, COL_PUMPKIN };
  face.drawWedgeLine(cx, cy - 42 * k, cx + 5 * k, cy - 53 * k, 5 * k, 3.5f * k, COL_STEM);
  for (int i = 0; i < 3; i++) {
    int w = 2 * hw[i] * k, h = 2 * hh[i] * k;
    face.fillSmoothRoundRect((int)(cx - hw[i] * k), (int)(cy - hh[i] * k), w, h, min(w, h) / 2, cols[i]);
  }

  // glowing triangle eyes and nose
  float eh = 20 * k * open;
  for (int s = -1; s <= 1; s += 2) {
    float x = cx + s * 24 * k, y = cy - 4 * k;
    if (eh < 3) face.drawWideLine(x - 11 * k, y, x + 11 * k, y, 1.5f, COL_GLOW);
    else        face.fillTriangle(x - 12 * k, y, x + 12 * k, y, x, y - eh, COL_GLOW);
  }
  face.fillTriangle(cx - 4 * k, cy + 6 * k, cx + 4 * k, cy + 6 * k, cx, cy, COL_GLOW);

  // big grin with three teeth
  drawCurve(cx, cy + 13 * k, 29 * k, 11 * k, 4.5f * k, COL_GLOW);
  int t = max(2, (int)(7 * k));
  face.fillRect(cx - 14 * k - t / 2, cy + 14 * k, t, t, COL_PUMPKIN_2);
  face.fillRect(cx + 14 * k - t / 2, cy + 14 * k, t, t, COL_PUMPKIN_2);
  face.fillRect(cx - t / 2, cy + 23 * k, t, t, COL_PUMPKIN);
}


// ---------- Eid moon ----------

void drawStar(float x, float y, float r, uint16_t col) {
  face.drawWedgeLine(x, y, x, y - r, r * 0.3f, 0.3f, col);
  face.drawWedgeLine(x, y, x, y + r, r * 0.3f, 0.3f, col);
  face.drawWedgeLine(x, y, x - r, y, r * 0.3f, 0.3f, col);
  face.drawWedgeLine(x, y, x + r, y, r * 0.3f, 0.3f, col);
}

void drawCrescent(float x, float y, float r) {
  face.fillSmoothCircle(x, y, r, COL_GOLD);
  face.fillSmoothCircle(x + r * 0.42f, y - r * 0.18f, r * 0.82f, COL_BG);
}

// Stars twinkle one after the other
void drawTwinkle(float x, float y, float r, float t, int i) {
  drawStar(x, y, r * (0.7f + 0.3f * sinf(t * 2.5f + i * 1.7f)), COL_GLOW);
}


// ---------- Birthday cake ----------

// base = y of the plate, k = size
void drawCake(float cx, float base, float k, int candles, float t) {
  int x = cx - 24 * k, w = 48 * k;
  face.fillSmoothRoundRect((int)(cx - 31 * k), (int)base, (int)(62 * k), max(2, (int)(5 * k)), max(1, (int)(2 * k)), COL_ZZZ);
  face.fillSmoothRoundRect(x, (int)(base - 21 * k), w, (int)(21 * k), (int)(3 * k), COL_SPONGE);
  face.fillSmoothRoundRect(x, (int)(base - 25 * k), w, (int)(10 * k), (int)(4 * k), COL_HEART);
  for (int i = 0; i < 5; i++) {                                   // dripping icing
    face.fillSmoothCircle(cx + (i - 2) * 10 * k, base - (15 - (i % 2) * 3) * k, 4 * k, COL_HEART);
  }
  for (int i = 0; i < candles; i++) {
    float x = cx + (i - (candles - 1) / 2.0f) * 14 * k, top = base - 36 * k;
    face.drawWideLine(x, base - 25 * k, x, top, max(0.9f, 1.6f * k), i % 2 ? COL_EYE : COL_SPARKLE);
    float f = sinf(t * 13 + i * 2) * 0.8f * k;                     // flicker
    face.drawWedgeLine(x, top - 4 * k, x + f, top - 10 * k, max(1.4f, 2.8f * k), 0.4f, COL_SUN);
  }
}


// ---------- Called while drawing the face ----------

// Behind the face
void drawHolidayBack(unsigned long now) {
  float t = now / 1000.0f;
  int h = holidayToday();
  if (h == HOL_NEW_YEAR) drawFireworks(now);
  if (h == HOL_EID) {
    drawCrescent(19, 20, 12);
    drawTwinkle(40, 11, 4, t, 0);
    drawTwinkle(10, 46, 3, t, 1);
    drawTwinkle(64, 20, 3, t, 2);
  }
}

// In front of the face, at the bottom
void drawHolidayFront(unsigned long now) {
  if (holidayToday() == HOL_BIRTHDAY) drawCake(64, 123, 0.5f, 1, now / 1000.0f);
}

// Greeting card (first touch of the day)
void drawHolidayCard(unsigned long now, float open, float bob) {
  float t = now / 1000.0f;
  switch (holidayToday()) {
    case HOL_NEW_YEAR:
      drawFireworks(now);
      drawCurve(48, 48 + bob, 9, -7 * open, 2.2f, COL_EYE);       // happy ^ ^
      drawCurve(80, 48 + bob, 9, -7 * open, 2.2f, COL_EYE);
      drawBlush(32, 56 + bob);
      drawBlush(96, 56 + bob);
      drawOpenSmile(64, (int)(57 + bob), 5);
      break;

    case HOL_HALLOWEEN:
      drawPumpkin(64, 44 + bob, 0.7f, open);
      break;

    case HOL_EID:
      drawCrescent(64, 40 + bob, 24);
      drawTwinkle(74, 36 + bob, 7, t, 0);
      drawTwinkle(22, 24, 5, t, 1);
      drawTwinkle(106, 20, 5, t, 2);
      drawTwinkle(16, 62, 4, t, 3);
      drawTwinkle(110, 58, 4, t, 4);
      break;

    default: {
      const uint16_t cols[] = { COL_HEART, COL_SUN, COL_EYE, COL_ZZZ };
      for (int i = 0; i < 12; i++) {                              // confetti
        float p = fmodf(t * 0.25f + i * 0.29f, 1.0f);
        face.fillSmoothCircle(6 + (i * 41) % 118 + sinf(t * 2 + i) * 3, p * 74, 1.6f, cols[i % 4]);
      }
      drawCake(64, 68, 1.0f, 3, t);
      break;
    }
  }
  drawWrapped(holidayText(), 82, 126, COL_MOUTH);
}
