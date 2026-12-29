// =====================================================
// CLOCK — internet time, clock screen, bedside clock,
// quiet hours, midnight water reset, good-morning greeting
//
// Settings (timezone, 12/24 h, quiet hours) are at the top of pebble.
// =====================================================

const char *DAY_NAMES[]   = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
const char *MONTH_NAMES[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                              "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

bool sntpStarted  = false;
volatile bool timeSyncedFlag = false;   // set when an internet time sync finishes
bool timeWasValid = false;
int  lastDayKey   = -1;


// ---------- Time helpers ----------

bool timeValid() {
  return time(nullptr) > 1700000000;   // anything before 2023 means "not synced yet"
}

bool nowTm(struct tm &t) {
  if (!timeValid()) return false;
  time_t now = time(nullptr);
  localtime_r(&now, &t);
  return true;
}

int dayKey(const struct tm &t) {
  return (t.tm_year + 1900) * 1000 + t.tm_yday;
}

// "3:45" (+ "PM" in 12-hour mode)
void formatTime(const struct tm &t, char *hhmm, size_t n, const char **ampm) {
  int h = t.tm_hour;
  if (CLOCK_12H) {
    *ampm = h < 12 ? "AM" : "PM";
    h %= 12;
    if (h == 0) h = 12;
  } else {
    *ampm = "";
  }
  snprintf(hhmm, n, CLOCK_12H ? "%d:%02d" : "%02d:%02d", h, t.tm_min);
}


void onTimeSync(struct timeval *tv) {
  timeSyncedFlag = true;
}

// Called when WiFi comes on: sync again on this connection
void clockRequestSync() {
  sntpStarted = false;
  timeSyncedFlag = false;
}

bool clockSyncedThisSession() { return timeSyncedFlag; }


// ---------- Called from the main sketch ----------

void clockLoop(unsigned long now) {
  // Start internet time once WiFi is up
  if (!sntpStarted && WiFi.status() == WL_CONNECTED) {
    sntp_set_time_sync_notification_cb(onTimeSync);
    configTzTime(TIMEZONE, "pool.ntp.org", "time.nist.gov");
    sntpStarted = true;
    Serial.println("Syncing time...");
  }

  static unsigned long lastCheck = 0;
  if (now - lastCheck < 1000) return;
  lastCheck = now;

  struct tm t;
  if (!nowTm(t)) return;
  int key = dayKey(t);

  if (!timeWasValid) {
    timeWasValid = true;
    lastDayKey = key;
    // Restore today's water count (survives restarts)
    if (prefs.getInt("cupsDay", 0) == key) cupsToday += prefs.getInt("cups", 0);
    clockSaveCups();
    char hhmm[8]; const char *ampm;
    formatTime(t, hhmm, sizeof(hhmm), &ampm);
    Serial.printf("Time synced: %s %s, %s %s %d — %d cups today\n",
                  hhmm, ampm, DAY_NAMES[t.tm_wday], MONTH_NAMES[t.tm_mon], t.tm_mday, cupsToday);
    return;
  }

  // Midnight: new day, fresh water count
  if (key != lastDayKey) {
    lastDayKey = key;
    cupsToday = 0;
    clockSaveCups();
    Serial.println("New day! Water count reset");
  }
}

void clockSaveCups() {
  struct tm t;
  if (!nowTm(t)) return;
  prefs.putInt("cupsDay", dayKey(t));
  prefs.putInt("cups", cupsToday);
}

bool isQuietHours() {
  struct tm t;
  if (!nowTm(t)) return false;
  int h = t.tm_hour;
  if (cfgQuietStart <= cfgQuietEnd) return h >= cfgQuietStart && h < cfgQuietEnd;
  return h >= cfgQuietStart || h < cfgQuietEnd;     // range that crosses midnight
}

// First touch of the day, in the morning
bool clockShouldGreet() {
  struct tm t;
  if (!nowTm(t)) return false;
  if (t.tm_hour < 5 || t.tm_hour >= 12) return false;
  return prefs.getInt("greetDay", 0) != dayKey(t);
}

void clockMarkGreeted() {
  struct tm t;
  if (nowTm(t)) prefs.putInt("greetDay", dayKey(t));
}


// ---------- Drawing ----------

void drawSun(float x, float y, float r, float t) {
  for (int i = 0; i < 8; i++) {
    float a = (i * 45 + t * 30) * DEG_TO_RAD;
    face.drawWideLine(x + cosf(a) * (r + 2.5f), y + sinf(a) * (r + 2.5f),
                      x + cosf(a) * (r + 5.5f), y + sinf(a) * (r + 5.5f), 1.0f, COL_SUN);
  }
  face.fillSmoothCircle(x, y, r, COL_SUN);
}

// Big clock screen (double tap)
void drawClockCard(unsigned long now, float open, float bob) {
  float hy = 18 + bob;
  drawEye(48, hy, 12, 16, open);
  drawEye(80, hy, 12, 16, open);

  struct tm t;
  if (!nowTm(t)) {
    drawWrapped(WiFi.status() == WL_CONNECTED ? "Getting the time..." : "Connect WiFi to see the time",
                36, 124, COL_MOUTH);
    return;
  }

  char hhmm[8]; const char *ampm;
  formatTime(t, hhmm, sizeof(hhmm), &ampm);

  // time + AM/PM, centred together
  face.setTextDatum(lgfx::top_left);
  face.setTextSize(1);
  face.setFont(&fonts::FreeSansBold12pt7b);
  int tw = face.textWidth(hhmm);
  face.setFont(&fonts::FreeSansBold9pt7b);
  int aw = CLOCK_12H ? face.textWidth(ampm) + 3 : 0;
  int x0 = FACE_CX - (tw + aw) / 2;

  face.setFont(&fonts::FreeSansBold12pt7b);
  face.setTextColor(COL_MOUTH);
  face.drawString(hhmm, x0, 42);
  if (CLOCK_12H) {
    face.setFont(&fonts::FreeSansBold9pt7b);
    face.setTextColor(COL_EYE);
    face.drawString(ampm, x0 + tw + 3, 46);
  }

  // date
  char date[20];
  snprintf(date, sizeof(date), "%s, %s %d", DAY_NAMES[t.tm_wday], MONTH_NAMES[t.tm_mon], t.tm_mday);
  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextDatum(lgfx::top_center);
  face.setTextColor(COL_EYE);
  face.drawString(date, FACE_CX, 70);

  // water so far today
  char cups[24];
  snprintf(cups, sizeof(cups), "water: %d cup%s", cupsToday, cupsToday == 1 ? "" : "s");
  face.setTextColor(COL_ZZZ);
  face.drawString(cups, FACE_CX, 94);
  drawAlarmLine();

  face.setFont(&fonts::Font0);
  face.setTextDatum(lgfx::top_left);
}

// ---------- Big playful clock (while Pebble is asleep) ----------

const float BIG_R = 4.3f;             // half the thickness of the strokes
const int HOP_RUNS = 3;               // every hour, hops run across the numbers this many times
const unsigned long HOP_RUN_MS = 1600;

// Candy colours. They move along one place every minute.
const uint16_t BIG_COLORS[] = {
  lgfx::color565(120, 205, 255),      // sky blue
  lgfx::color565(255, 140, 175),      // pink
  lgfx::color565(255, 205,  80),      // yellow
  lgfx::color565(130, 235, 180),      // mint
  lgfx::color565(190, 165, 255),      // lavender
};

// Where the number being drawn is, how much it leans, and its stretch (1 = normal)
float bigX, bigY, bigTilt, bigTall;

void bigPoint(float x, float y, float &sx, float &sy) {
  x *= 0.9f * (2 - bigTall);                       // squashed = wider
  y = 20 - (20 - y) * bigTall;                     // feet stay on the ground
  sx = bigX + x * cosf(bigTilt) - y * sinf(bigTilt);
  sy = bigY + x * sinf(bigTilt) + y * cosf(bigTilt);
}

void bigLine(float x0, float y0, float x1, float y1, uint16_t col) {
  float ax, ay, bx, by;
  bigPoint(x0, y0, ax, ay);
  bigPoint(x1, y1, bx, by);
  face.drawWideLine(ax, ay, bx, by, BIG_R, col);
}

// Part of an oval. Degrees go clockwise: 0 = right, 90 = bottom, 180 = left, 270 = top
void bigArc(float cx, float cy, float rx, float ry, float from, float to, uint16_t col) {
  int n = max(2, (int)((to - from) / 20));
  float px = 0, py = 0;
  for (int i = 0; i <= n; i++) {
    float a = (from + (to - from) * i / n) * DEG_TO_RAD;
    float x = cx + rx * cosf(a), y = cy + ry * sinf(a);
    if (i) bigLine(px, py, x, y, col);
    px = x; py = y;
  }
}

int bigWidth(char c) { return c == ':' ? 9 : c == '1' ? 14 : 24; }

// One chubby number around (0, 0), from -20 (top) to 20 (bottom)
void drawBigDigit(char c, uint16_t col) {
  switch (c) {
    case ':':
      bigLine(0, -9, 0, -9, col);
      bigLine(0, 9, 0, 9, col);
      break;
    case '0':
      bigArc(0, -11.5f, 8.5f, 8.5f, 180, 360, col);
      bigArc(0, 11.5f, 8.5f, 8.5f, 0, 180, col);
      bigLine(-8.5f, -11.5f, -8.5f, 11.5f, col);
      bigLine(8.5f, -11.5f, 8.5f, 11.5f, col);
      break;
    case '1':
      bigLine(3, -20, 3, 20, col);
      bigLine(3, -20, -3, -14, col);
      break;
    case '2':
      bigArc(0, -11.5f, 8.5f, 8.5f, 190, 395, col);
      bigLine(7, -6.6f, -8.5f, 20, col);
      bigLine(-8.5f, 20, 8.5f, 20, col);
      break;
    case '3':
      bigArc(0, -10.5f, 8, 9.5f, 200, 450, col);
      bigArc(0, 9.5f, 8.5f, 10.5f, 270, 520, col);
      break;
    case '4':
      bigLine(4, -20, -8.5f, 8, col);
      bigLine(-8.5f, 8, 8.5f, 8, col);
      bigLine(4, -20, 4, 20, col);
      break;
    case '5':
      bigLine(7.5f, -20, -6, -20, col);
      bigLine(-6, -20, -7, -1, col);
      bigArc(0, 8, 8.5f, 12, 225, 510, col);
      break;
    case '7':
      bigLine(-8.5f, -20, 8.5f, -20, col);
      bigLine(8.5f, -20, -3, 20, col);
      break;
    case '8':
      bigArc(0, -10.5f, 7.5f, 9.5f, 0, 360, col);
      bigArc(0, 9.5f, 8.5f, 10.5f, 0, 360, col);
      break;
    case '6':
    case '9': {
      float s = (c == '6') ? 1 : -1;               // a 9 is a 6 upside down
      bigArc(0, 9.5f * s, 8.5f, 10.5f, 0, 360, col);
      float px = -8.5f * s, py = 9.5f * s;
      for (int i = 1; i <= 6; i++) {               // curved stem
        float u = i / 6.0f, v = 1 - u;
        float nx = s * (-8.5f * v * v - 17 * u * v + 4 * u * u);
        float ny = s * (9.5f * v * v - 16 * u * v - 20 * u * u);
        bigLine(px, py, nx, ny, col);
        px = nx; py = ny;
      }
      break;
    }
  }
}

// Just the time, nothing else. Returns false if the time isn't known yet.
bool drawRestingClock(unsigned long now, float y) {
  struct tm t;
  if (!nowTm(t)) return false;
  char hhmm[8]; const char *ampm;
  formatTime(t, hhmm, sizeof(hhmm), &ampm);
  bool night = isQuietHours();                     // dim and calm: no colours, no hops

  // A new hour: hop!
  static long hopHour = -1;
  static unsigned long hopAt = 0;
  long hour = dayKey(t) * 24L + t.tm_hour;
  if (t.tm_min == 0 && hour != hopHour) {
    hopHour = hour;
    hopAt = now;
  }
  bool hopping = !night && hopHour == hour && now - hopAt < HOP_RUNS * HOP_RUN_MS;

  const int gap = 3;
  int total = -gap;
  for (const char *p = hhmm; *p; p++) total += bigWidth(*p) + gap;
  float x = FACE_CX - total / 2.0f;

  for (int i = 0; hhmm[i]; i++) {
    int w = bigWidth(hhmm[i]);
    float sway = (now % 3600) / 3600.0f * 2 * PI + i * 1.1f;
    bigX = x + w / 2.0f;
    bigY = y;
    bigTilt = 0;
    bigTall = 1;

    if (!night) {
      bigY += sinf(sway) * 2.5f;
      bigTilt = cosf(sway) * 0.07f;

      // hop! one number after the other, with a little squash on landing
      float h = hopping ? ((now - hopAt) % HOP_RUN_MS) / 1000.0f - i * 0.14f : -1;
      if (h > 0 && h < 0.45f) {
        float up = sinf(h / 0.45f * PI);
        bigY -= up * 20;
        bigTall = 1 + 0.08f * up;
      } else if (h >= 0.45f && h < 0.65f) {
        bigTall = 1 - 0.2f * sinf((h - 0.45f) / 0.2f * PI);
      }
    }

    uint16_t col = night ? COL_EYE_DIM : BIG_COLORS[(i + t.tm_min) % 5];
    drawBigDigit(hhmm[i], col);
    x += w + gap;
  }
  return true;
}

// "Good morning!" card
void drawMorningCard(unsigned long now, float open, float bob) {
  float t = now / 1000.0f;
  float hy = 22 + bob;
  drawCurve(FACE_CX - 16, hy + 3, 7, -5 * open, 2.0f, COL_EYE);
  drawCurve(FACE_CX + 16, hy + 3, 7, -5 * open, 2.0f, COL_EYE);
  drawBlush(FACE_CX - 34, hy + 8);
  drawBlush(FACE_CX + 34, hy + 8);
  drawSun(112, 14, 5, t);
  if (weatherValid()) {
    drawWrapped("Good morning!", 36, 96, COL_MOUTH);
    drawWeatherMini(102);                 // e.g.  ☀ 12°  Sunny
  } else {
    drawWrapped("Good morning!", 40, 124, COL_MOUTH);
  }
}
