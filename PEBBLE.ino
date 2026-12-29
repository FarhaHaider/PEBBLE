#include <LovyanGFX.hpp>
#include <lgfx/utility/lgfx_qrcode.h>   // QR code for the settings page
#include <Preferences.h>   // small permanent storage (intro seen, WiFi details)
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_sntp.h>
#include <HTTPClient.h>
#include <ESP_I2S.h>
#include "src/settings_page.h"
#include "src/voice_data.h"   // Pebble's voice clips (made by tools/make_voice.py)
// WiFi setup hotspot lives in the wifi tab, weather in the weather tab

// =====================================================
// ST7735 1.44" (128x128) CONFIGURATION
// =====================================================

class LGFX : public lgfx::LGFX_Device {

  lgfx::Panel_ST7735S panel;
  lgfx::Bus_SPI bus;

public:

  LGFX() {
    {
      auto cfg = bus.config();

      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;

      // 10 MHz works on the breadboard; drop to 4000000 if you ever see speckles
      cfg.freq_write = 10000000;
      cfg.freq_read  = 2000000;

      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = 0;

      // XIAO ESP32-S3
      cfg.pin_sclk = 7;     // D8
      cfg.pin_mosi = 9;     // D10
      cfg.pin_miso = -1;
      cfg.pin_dc   = 4;     // D3

      bus.config(cfg);
      panel.setBus(&bus);
    }
    {
      auto cfg = panel.config();

      cfg.pin_cs  = 2;      // D1
      cfg.pin_rst = 3;      // D2
      cfg.pin_busy = -1;

      // 1.44" square screen: the chip is set up for 128x128
      cfg.memory_width  = 128;
      cfg.memory_height = 128;
      cfg.panel_width   = 128;
      cfg.panel_height  = 128;

      cfg.offset_x = 2;
      cfg.offset_y = 1;
      cfg.offset_rotation = 0;

      cfg.readable = false;
      cfg.invert = false;
      cfg.rgb_order = false;

      panel.config(cfg);
    }
    setPanel(&panel);
  }
};

LGFX lcd;
LGFX_Sprite face(&lcd);   // off-screen canvas: draw here, then push in one go (no flicker)

#define TOUCH_PIN 1       // D0 — TTP223 OUT (HIGH while touched)


// =====================================================
// TIMINGS — set DEMO_MODE to true to test everything in about a minute
// =====================================================

#define DEMO_MODE false

// The "Hi, I'm Pebble!" intro plays only on the very first boot.
// Set to true to see it on every boot (handy while testing).
#define ALWAYS_SHOW_INTRO false

// ---------- WiFi ----------
// TEST: set to false to turn WiFi off completely. If the touch sensor
// behaves perfectly with WiFi off, WiFi interference is the culprit.
#define WIFI_ENABLED true

// Save mode: WiFi is switched on only briefly to sync the clock, then off,
// because the radio disturbs the touch sensor. Re-syncs every few hours.
#define WIFI_SAVE_MODE true
#define WIFI_RESYNC_HOURS 6

// ---------- Clock ----------
#define TIMEZONE "EST5EDT,M3.2.0,M11.1.0"   // Toronto (handles daylight saving)
#define CLOCK_12H true                      // false = 24-hour clock
#define QUIET_START_HOUR 0                  // quiet hours: no quotes / water reminders
#define QUIET_END_HOUR   8                  // from midnight until 8 am

// ---------- Weather ----------
#define WEATHER_LAT  43.65                  // Toronto
#define WEATHER_LON -79.38
#define TEMP_FAHRENHEIT false               // true = °F
#define WEATHER_EVERY_MIN 30                // check every 30 minutes

// ---------- Sound ----------
#define SOUND_ENABLED true
#define SOUND_VOLUME  0.25f                 // 0.0 – 1.0 (quieter automatically at night)
#define SPK_BCLK D6                         // MAX98357A amp pins
#define SPK_LRC  D7
#define SPK_DIN  D9

// ---------- Voice ----------
#define VOICE_ENABLED true                  // false = chirps only, no talking
#define VOICE_BOOST   1.8f                  // voice loudness compared to the chirps
#define VOICE_WORD_GAP_MS 70                // pause between words in sentences ("It's · twelve · degrees")

// ---------- Idle moments (looks around, yawns, sneezes, hums, butterfly) ----------
#define IDLE_MOMENTS true                   // false = Pebble just sits and blinks
#define IDLE_SOUNDS  true                   // false = keep the moments silent (always silent in quiet hours)

// ---------- Holiday looks ----------
#define SANTA_HAT true                      // wear a Santa hat in December
#define SANTA_HAT_ALWAYS false              // true = wear it all year (or to try it without WiFi)
#define HOLIDAY_LOOKS true                  // New Year, Halloween, Eid and birthday
#define BIRTHDAY_MONTH 0                    // your birthday, e.g. 7 and 21 for July 21 (0 = not set)
#define BIRTHDAY_DAY   0
#define HOLIDAY_TEST   0                   // try one now: 1 New Year, 2 Halloween, 3 Eid, 4 birthday (0 = off)

// ---------- Reminders and focus timer (minutes) ----------
#define WATER_EVERY_MIN 45                  // water reminder
#define QUOTE_EVERY_MIN 40                  // uplifting quote
#define FOCUS_MIN       25                  // focus timer (triple tap)
#define BREAK_MIN        5                  // break after focusing

// ---------- Alarm (easiest to set on your phone) ----------
#define ALARM_ON         false
#define ALARM_HOUR       7                  // 0 – 23
#define ALARM_MINUTE     0
#define ALARM_DAYS       0                  // 0 = every day, 1 = Monday to Friday, 2 = weekends
#define ALARM_VOLUME     0.5f               // 0.0 – 1.0, separate from the other sounds
#define ALARM_SNOOZE_MIN 9

// ---------- Settings you can change on your phone ----------
// Hold Pebble for 3 seconds to open the settings page (wifi_settings tab).
// They start with the values above; what you save on the phone wins.
float cfgVolume     = SOUND_VOLUME;
bool  cfgVoice      = VOICE_ENABLED;
bool  cfgIdleSounds = IDLE_SOUNDS;
int   cfgWaterMin   = WATER_EVERY_MIN;
int   cfgQuoteMin   = QUOTE_EVERY_MIN;
int   cfgFocusMin   = FOCUS_MIN;
int   cfgBreakMin   = BREAK_MIN;
int   cfgQuietStart = QUIET_START_HOUR;
int   cfgQuietEnd   = QUIET_END_HOUR;
int   cfgBdayMonth  = BIRTHDAY_MONTH;
int   cfgBdayDay    = BIRTHDAY_DAY;
bool  cfgHolidays   = HOLIDAY_LOOKS;
bool  cfgDemo       = DEMO_MODE;
bool  cfgAlarmOn    = ALARM_ON;
int   cfgAlarmTime  = ALARM_HOUR * 60 + ALARM_MINUTE;   // minutes after midnight
int   cfgAlarmDays  = ALARM_DAYS;
float cfgAlarmVolume = ALARM_VOLUME;

const int MAX_MY_QUOTES = 20;
String myQuotes[MAX_MY_QUOTES];             // your own quotes from the phone
int numMyQuotes = 0;

// How long things take (demo mode : normal)
unsigned long sleepyAfter() { return cfgDemo ? 20000UL :  3UL * 60 * 1000; }   // no touch -> sleepy
unsigned long asleepAfter() { return cfgDemo ? 40000UL :  5UL * 60 * 1000; }   // no touch -> asleep
unsigned long waterSnooze() { return cfgDemo ? 15000UL : 10UL * 60 * 1000; }   // long press while thirsty
unsigned long idleEvery()   { return cfgDemo ?  5000UL : 25UL * 1000; }        // idle moment about this often
unsigned long waterEvery()  { return cfgDemo ? 60000UL : cfgWaterMin * 60000UL; }
unsigned long quoteEvery()  { return cfgDemo ? 30000UL : cfgQuoteMin * 60000UL; }
unsigned long focusTime()   { return cfgDemo ? 60000UL : cfgFocusMin * 60000UL; }
unsigned long breakTime()   { return cfgDemo ? 20000UL : cfgBreakMin * 60000UL; }

const unsigned long LONG_PRESS_MS  = 700;
const unsigned long SETTINGS_HOLD_MS = 3000;   // hold this long to open the settings page
const unsigned long QUOTE_SHOW_MS  = 12000;   // how long a quote stays up (tap to dismiss early)
const unsigned long CLOCK_SHOW_MS  = 12000;   // clock screen after a double tap
const unsigned long WEATHER_SHOW_MS = 20000;   // weather screen (tap to close early)
const unsigned long DOUBLE_TAP_MS  = 450;     // max gap: end of 1st tap -> start of 2nd


// =====================================================
// UPLIFTING QUOTES — add your own! Keep them short (the screen is tiny).
// love = true shows little hearts instead of happy eyes.
// =====================================================

struct Quote { const char *text; bool love; };

const Quote QUOTES[] = {
  { "Keep going!",                          false },
  { "You're doing amazing!",                true  },
  { "Take a quick break and stretch",       false },
  { "Feeling fidgety? Go for a short walk", false },
  { "Proud of you!",                        true  },
  { "One step at a time",                   false },
  { "Breathe in... breathe out",            false },
  { "You've got this!",                     false },
  { "Roll your shoulders back",             false },
  { "Rest your eyes: look far away",        false },
  { "Small progress is still progress",     false },
  { "Don't forget to smile :)",             true  },
  { "Sit up tall, superstar!",              false },
  { "Mistakes help you learn",              false },
  { "Have you had a snack?",                false },
  { "I believe in you!",                    true  },

  // --- encouragement ---
  { "You're stronger than you think",       false },
  { "Every day is a fresh start",           false },
  { "Done is better than perfect",          false },
  { "You make the world brighter",          true  },
  { "Hard work pays off!",                  false },
  { "Be proud of how far you've come",      true  },
  { "You can do hard things",               false },
  { "Believe in yourself!",                 false },
  { "Your effort matters",                  false },
  { "Little wins count too!",               false },
  { "You're on the right track",            false },
  { "Keep shining!",                        true  },
  { "Today is a good day to try",           false },
  { "You are enough",                       true  },
  { "Focus on progress, not perfection",    false },

  // --- self-care & breaks ---
  { "Time for a little stretch!",           false },
  { "Unclench your jaw :)",                 false },
  { "Relax your shoulders",                 false },
  { "Blink a few times, eyes need love too", false },
  { "Stand up and wiggle!",                 false },
  { "Take three deep breaths",              false },
  { "Go get some fresh air",                false },
  { "Wiggle your toes!",                    false },
  { "Be kind to yourself today",            true  },
  { "Rest is productive too",               false },
  { "Check your posture!",                  false },
  { "Shake out your hands",                 false },

  // --- fun & friendly ---
  { "Pebble thinks you're awesome!",        true  },
  { "Beep boop... you rock!",               false },
  { "Hi friend! Just checking in",          true  },
  { "You + coffee = unstoppable",           false },
  { "Smile! Pebble is watching :)",         false },
  { "High five! *pat my head*",             false },
  { "You're my favourite human",            true  },
  { "Dance break? Just 10 seconds!",        false },
};
const int NUM_QUOTES = sizeof(QUOTES) / sizeof(QUOTES[0]);


// =====================================================
// LOOK & FEEL — tweak these
// =====================================================

#define FACE_CX 64
#define FACE_CY 64

// Soft colours (R, G, B)
const uint16_t COL_BG      = lgfx::color565( 10,  12,  24);  // deep navy
const uint16_t COL_EYE     = lgfx::color565(120, 205, 255);  // soft sky blue
const uint16_t COL_SPARKLE = lgfx::color565(255, 255, 255);
const uint16_t COL_BLUSH   = lgfx::color565(255, 120, 160);
const uint16_t COL_MOUTH   = lgfx::color565(235, 240, 255);
const uint16_t COL_HEART   = lgfx::color565(255,  95, 140);
const uint16_t COL_TEAR    = lgfx::color565(150, 215, 255);
const uint16_t COL_ZZZ     = lgfx::color565(170, 180, 255);
const uint16_t COL_WATER   = lgfx::color565( 80, 170, 255);
const uint16_t COL_SUN     = lgfx::color565(255, 205,  80);

// Dimmed versions for when Pebble is fast asleep
const uint16_t COL_EYE_DIM   = lgfx::color565( 40,  75, 100);
const uint16_t COL_BLUSH_DIM = lgfx::color565( 95,  45,  65);
const uint16_t COL_ZZZ_DIM   = lgfx::color565( 70,  75, 120);

const int EYE_W   = 24;
const int EYE_H   = 34;
const int EYE_GAP = 26;     // distance of each eye from the face centre


// =====================================================
// EXPRESSIONS
// =====================================================

// The first NUM_MOODS are the ones you cycle through with a tap.
// The rest are reactions Pebble shows on its own.
enum Expr {
  NORMAL, HAPPY, LOVE, SURPRISED, SLEEPY, SAD, WINK,
  NUM_MOODS,
  GIGGLE = NUM_MOODS, ASLEEP, THIRSTY, DRANK, QUOTE, CONNECTED, CLOCK, MORNING, WEATHER,
  FOCUS, CHEER, IDLE, HOLIDAY, ALARM, SNOOZED, GAME
};
const char *EXPR_NAMES[] = {
  "normal", "happy", "love", "surprised", "sleepy", "sad", "wink",
  "giggle", "asleep", "thirsty", "drank", "quote", "connected", "clock", "morning", "weather",
  "focus", "cheer", "idle", "holiday", "alarm", "snoozed", "coin/dice"
};

// All of Pebble's sounds (played by the sound tab)
enum SoundId {
  SND_BIP, SND_HAPPY, SND_LOVE, SND_WAKE, SND_YAWN, SND_SAD, SND_WINK,
  SND_GIGGLE, SND_WATER, SND_DRANK, SND_QUOTE, SND_CLOCK, SND_WEATHER,
  SND_MORNING, SND_CONNECTED, SND_HELLO, SND_SNOOZE,
  SND_FOCUS, SND_CHEER, SND_SNEEZE, SND_HUM,
  SND_FIREWORK, SND_SPOOKY, SND_EID, SND_BIRTHDAY,
  SND_ALARM, SND_COIN, SND_DICE
};

int mood = NORMAL;         // what you picked with taps
int expr = NORMAL;         // what's on screen right now
int pendingExpr = -1;      // switched in at the middle of a blink

int cupsToday = 0;


// =====================================================
// STATE
// =====================================================

enum State {
  ST_AWAKE,      // showing your chosen mood
  ST_SLEEPY,     // ignored for a while
  ST_ASLEEP,     // ignored for a long while
  ST_REACTION,   // short reaction (giggle, waking up, drank) then back to mood
  ST_THIRSTY,    // water reminder showing, waiting for a tap
  ST_FOCUS,      // focus timer showing
  ST_ALARM       // alarm ringing
};

State state = ST_AWAKE;
unsigned long reactionUntil   = 0;
unsigned long lastInteraction = 0;
unsigned long nextWaterAt     = 0;
unsigned long nextQuoteAt     = 0;
unsigned long nextThirstySoundAt = 0;   // water chime repeats until you drink
bool waterSpoken = false;               // "Time to drink some water!" said yet?
unsigned long quoteShownAt    = 0;
int currentQuote = 0;


// =====================================================
// DRAWING HELPERS  (all "Smooth"/"Wide"/"Wedge" calls are anti-aliased)
// =====================================================

// Jelly-bean eye with sparkles. openness: 1 = open, 0 = closed
void drawEye(float cx, float cy, float w, float h, float openness) {
  h *= openness;
  if (h < 5) {
    face.drawWideLine(cx - w / 2 + 2, cy, cx + w / 2 - 2, cy, 2.0f, COL_EYE);
    return;
  }
  int r = min((int)(w / 2), (int)(h / 2));
  face.fillSmoothRoundRect((int)(cx - w / 2), (int)(cy - h / 2), (int)w, (int)h, r, COL_EYE);

  if (openness > 0.6f) {
    face.fillSmoothCircle(cx + w * 0.17f, cy - h / 2 + 9, 4.5f, COL_SPARKLE);
    face.fillSmoothCircle(cx - w * 0.2f,  cy + h / 2 - 9, 2.0f, COL_SPARKLE);
  }
}

// Smooth curve: corners at cy, middle at cy + depth.
// depth > 0 = smile / closed eye (‿), depth < 0 = happy eye / frown (^ ∩)
void drawCurve(float cx, float cy, float halfW, float depth, float thick, uint16_t col) {
  const int N = 8;
  float px = 0, py = 0;
  for (int i = 0; i <= N; i++) {
    float x = -halfW + 2 * halfW * i / N;
    float u = x / halfW;
    float y = depth * (1 - u * u);
    if (i) face.drawWideLine(cx + px, cy + py, cx + x, cy + y, thick, col);
    px = x; py = y;
  }
}

void drawHeart(float cx, float cy, float s, uint16_t col) {
  float lx = cx - s * 0.5f, rx = cx + s * 0.5f, ly = cy - s * 0.25f;
  float r = s * 0.55f;
  face.fillSmoothCircle(lx, ly, r, col);
  face.fillSmoothCircle(rx, ly, r, col);
  face.drawWedgeLine(lx, ly, cx, cy + s, r, 1.0f, col);
  face.drawWedgeLine(rx, ly, cx, cy + s, r, 1.0f, col);
  face.fillSmoothCircle(lx - s * 0.1f, ly - s * 0.15f, 2, COL_SPARKLE);
}

void drawBlush(float cx, float cy, uint16_t col = COL_BLUSH) {
  face.fillSmoothRoundRect((int)cx - 7, (int)cy - 3, 14, 7, 3, col);
}

void drawSmile(float cx, float cy) {
  drawCurve(cx, cy, 6, 4, 1.2f, COL_MOUTH);
}

void drawTear(float x, float y) {
  face.drawWedgeLine(x, y - 6, x, y, 0.4f, 2.6f, COL_TEAR);
  face.fillSmoothCircle(x, y, 3, COL_TEAR);
}

// Big water drop icon (x, y = centre of the round bottom)
void drawDrop(float x, float y, float r) {
  face.drawWedgeLine(x, y - r * 2.2f, x, y, 0.6f, r, COL_WATER);
  face.fillSmoothCircle(x, y, r, COL_WATER);
  face.fillSmoothCircle(x - r * 0.35f, y - r * 0.2f, max(1.0f, r * 0.25f), COL_SPARKLE);
}

void drawOpenSmile(float cx, float cy, float r) {
  face.fillSmoothCircle(cx, cy - 2, r, COL_MOUTH);
  face.fillRect(cx - r - 1, cy - 3 - r, 2 * r + 2, r + 1, COL_BG);
}

// WiFi symbol: dot + two arcs, (x, y) = the dot
void drawWifiIcon(int x, int y, int s, uint16_t col) {
  face.fillSmoothCircle(x, y, max(1, s / 3), col);
  face.fillArc(x, y, s,         s + s / 2,     225, 315, col);
  face.fillArc(x, y, s * 2 + 1, s * 2 + s / 2 + 1, 225, 315, col);
}

void drawCaption(const char *text, uint16_t col) {
  // Bigger, rounder font than the default tiny pixel font
  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextSize(1);
  face.setTextColor(col);
  face.setTextDatum(lgfx::top_center);
  face.drawString(text, FACE_CX, 108);
  face.setTextDatum(lgfx::top_left);
  face.setFont(&fonts::Font0);      // back to default for the zzz
}

// Word-wraps text to the screen width and centres it vertically between top and bottom
void drawWrapped(const char *text, int top, int bottom, uint16_t col) {
  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextSize(1);
  face.setTextColor(col);
  face.setTextDatum(lgfx::top_center);

  const int maxW = 120, maxLines = 5;
  String lines[maxLines];
  int n = 0;
  String line, word;
  String s = String(text) + " ";

  for (unsigned int i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c != ' ') { word += c; continue; }
    String tryLine = line.length() ? line + " " + word : word;
    if (face.textWidth(tryLine) > maxW && line.length() && n < maxLines) {
      lines[n++] = line;
      line = word;
    } else {
      line = tryLine;
    }
    word = "";
  }
  if (line.length() && n < maxLines) lines[n++] = line;

  int lineH = n > 4 ? 17 : 19;
  int y = top + ((bottom - top) - n * lineH) / 2;
  for (int i = 0; i < n; i++) face.drawString(lines[i], FACE_CX, y + i * lineH);

  face.setFont(&fonts::Font0);
  face.setTextDatum(lgfx::top_left);
}

void drawZzz(unsigned long now, float x, float y, unsigned long period, uint16_t col) {
  float p  = (now % period) / (float)period;
  float p2 = fmodf(p + 0.5f, 1.0f);
  face.setTextColor(col);
  face.setTextSize(1);
  face.drawString("z", x + p * 4,       y - p * 16);
  face.setTextSize(2);
  face.drawString("z", x + 2 + p2 * 4,  y - p2 * 16);
}


// =====================================================
// DRAW ONE FRAME
// =====================================================

void drawFace(unsigned long now, float open) {
  float t = now / 1000.0f;
  bool sleepyish = (expr == SLEEPY || expr == ASLEEP);

  // Gentle breathing bob (slower and deeper when sleepy)
  float bob = sleepyish ? sinf(t * 1.2f) * 2.5f : sinf(t * 2.0f) * 1.5f;

  // Giggle: wiggle side to side and bounce
  float fcx = FACE_CX;
  if (expr == GIGGLE) {
    fcx += sinf(t * 35.0f) * 2.5f;
    bob -= fabsf(sinf(t * 12.0f)) * 3.0f;
  }

  float cy = FACE_CY + bob;
  float ey = cy - 6;                       // eye line
  float lx = fcx - EYE_GAP;                // left eye x
  float rx = fcx + EYE_GAP;                // right eye x
  float my = cy + 20;                      // mouth line
  bool bigFace = (expr <= DRANK || expr == CHEER || expr == IDLE) && expr != ASLEEP;

  face.fillScreen(COL_BG);
  if (bigFace) drawHolidayBack(now);       // fireworks, moon
  bool clockOnly = false;                  // asleep: only the time is showing

  switch (expr) {

    case NORMAL:
      if (holidayPumpkin()) {
        drawPumpkin(fcx, cy + 7, 1.0f, open);
        break;
      }
      if (weatherSunglasses()) {
        drawSunglasses(lx, rx, ey);            // sunny day!
      } else {
        drawEye(lx, ey, EYE_W, EYE_H, open);
        drawEye(rx, ey, EYE_W, EYE_H, open);
      }
      drawBlush(fcx - 40, cy + 18);
      drawBlush(fcx + 40, cy + 18);
      drawSmile(fcx, my);
      drawWeatherExtras(now, rx, ey);          // rain cloud, snow, sweat
      if (weatherIsCold()) drawCaption("Ohhh, it's cold", COL_TEAR);   // 0 °C or below
      break;

    case HAPPY:
      // ^ ^ eyes
      drawCurve(lx, ey + 4, 11, -9 * open, 2.4f, COL_EYE);
      drawCurve(rx, ey + 4, 11, -9 * open, 2.4f, COL_EYE);
      drawBlush(fcx - 40, cy + 16);
      drawBlush(fcx + 40, cy + 16);
      // open D-shaped smile
      drawOpenSmile(fcx, my, 7);
      break;

    case LOVE: {
      // beating hearts
      float beat = 1.0f + 0.1f * fabsf(sinf(t * 5.0f));
      float s = 10.0f * beat * max(open, 0.2f);
      drawHeart(lx, ey - 2, s, COL_HEART);
      drawHeart(rx, ey - 2, s, COL_HEART);
      drawBlush(fcx - 40, cy + 18);
      drawBlush(fcx + 40, cy + 18);
      drawSmile(fcx, my);
      break;
    }

    case SURPRISED:
      // big round eyes with raised brows
      drawEye(lx, ey + 2, 32, 36, open);
      drawEye(rx, ey + 2, 32, 36, open);
      drawCurve(lx, ey - 24, 8, -4, 1.5f, COL_EYE);
      drawCurve(rx, ey - 24, 8, -4, 1.5f, COL_EYE);
      drawBlush(fcx - 42, cy + 22);
      drawBlush(fcx + 42, cy + 22);
      // little open "oh!" mouth
      face.fillSmoothRoundRect((int)fcx - 5, (int)my + 2, 10, 13, 5, COL_MOUTH);
      break;

    case SLEEPY:
      // closed ‿ ‿ eyes
      drawCurve(lx, ey, 10, 5, 1.8f, COL_EYE);
      drawCurve(rx, ey, 10, 5, 1.8f, COL_EYE);
      drawBlush(fcx - 40, cy + 16);
      drawBlush(fcx + 40, cy + 16);
      drawCurve(fcx, my, 4, 2, 1.0f, COL_MOUTH);
      drawZzz(now, rx + 12, ey - 14, 2400, COL_ZZZ);
      break;

    case SAD: {
      const float w = 22, h = 28;
      drawEye(lx, ey + 2, w, h, open);
      drawEye(rx, ey + 2, w, h, open);
      // droopy lids: cover the OUTER top corner of each eye
      float hh = h * open;
      if (hh >= 5) {
        float top = ey + 2 - hh / 2 - 2;
        float drop = top + hh * 0.5f;
        float lOut = lx - w / 2 - 2, lIn = lx + w / 2 + 2;
        float rOut = rx + w / 2 + 2, rIn = rx - w / 2 - 2;
        face.fillTriangle(lOut, top, lIn, top, lOut, drop, COL_BG);
        face.fillTriangle(rOut, top, rIn, top, rOut, drop, COL_BG);
        // soften the lid edge
        face.drawWideLine(lIn, top, lOut, drop, 1.0f, COL_BG);
        face.drawWideLine(rIn, top, rOut, drop, 1.0f, COL_BG);
      }
      // falling tear
      float p = (now % 1600) / 1600.0f;
      if (p < 0.85f) drawTear(lx - 6, ey + 18 + p * 22);
      // frown ∩
      drawCurve(fcx, my + 4, 6, -3, 1.2f, COL_MOUTH);
      break;
    }

    case WINK:
      drawEye(lx, ey, EYE_W, EYE_H, open);
      drawCurve(rx, ey + 4, 10, -8, 2.2f, COL_EYE);   // ^ wink
      drawBlush(fcx - 40, cy + 18);
      drawBlush(fcx + 40, cy + 18);
      drawSmile(fcx, my);
      break;

    // ---------- reactions ----------

    case GIGGLE:
      // squeezed-shut >< style happy eyes
      drawCurve(lx, ey + 3, 11, -7, 2.6f, COL_EYE);
      drawCurve(rx, ey + 3, 11, -7, 2.6f, COL_EYE);
      drawBlush(fcx - 40, cy + 14);
      drawBlush(fcx + 40, cy + 14);
      drawOpenSmile(fcx, my, 9);
      break;

    case ASLEEP:
      clockOnly = drawRestingClock(now, cy); // just the time, big and playful
      if (clockOnly) break;
      // time not known yet: dimmed closed eyes, slow zzz
      drawCurve(lx, ey, 10, 4, 1.6f, COL_EYE_DIM);
      drawCurve(rx, ey, 10, 4, 1.6f, COL_EYE_DIM);
      drawBlush(fcx - 40, cy + 16, COL_BLUSH_DIM);
      drawBlush(fcx + 40, cy + 16, COL_BLUSH_DIM);
      drawZzz(now, rx + 12, ey - 14, 4000, COL_ZZZ_DIM);
      break;

    case THIRSTY: {
      // tired eyes glancing up at a bobbing water drop
      const float w = 22, h = 30;
      float ex = 3, eyy = ey - 1;
      drawEye(lx + ex, eyy, w, h, open);
      drawEye(rx + ex, eyy, w, h, open);
      float hh = h * open;
      if (hh >= 5) {   // heavy flat lids
        float top = eyy - hh / 2;
        face.fillRect(lx + ex - w / 2 - 1, top - 1, w + 2, hh * 0.3f + 1, COL_BG);
        face.fillRect(rx + ex - w / 2 - 1, top - 1, w + 2, hh * 0.3f + 1, COL_BG);
      }
      drawCurve(fcx, my + 2, 5, -2, 1.2f, COL_MOUTH);      // little pout
      drawDrop(fcx + 50, 22 + sinf(t * 4.0f) * 3.0f, 6);
      // caption pulses so it catches your eye
      bool bright = (now / 600) % 2 == 0;
      drawCaption("drink water!", bright ? COL_TEAR : COL_ZZZ_DIM);
      break;
    }

    case DRANK: {
      drawCurve(lx, ey + 4, 11, -9 * open, 2.4f, COL_EYE);
      drawCurve(rx, ey + 4, 11, -9 * open, 2.4f, COL_EYE);
      drawBlush(fcx - 40, cy + 16);
      drawBlush(fcx + 40, cy + 16);
      drawOpenSmile(fcx, my, 7);
      drawDrop(fcx + 50, 22, 6);
      char buf[24];
      snprintf(buf, sizeof(buf), "cup #%d yay!", cupsToday);
      drawCaption(buf, COL_TEAR);
      break;
    }

    case QUOTE: {
      float hy = 20 + bob;
      // little face on top
      if (quoteLove(currentQuote)) {
        float s = 6.0f * (1.0f + 0.1f * fabsf(sinf(t * 5.0f)));
        drawHeart(fcx - 16, hy - 2, s, COL_HEART);
        drawHeart(fcx + 16, hy - 2, s, COL_HEART);
      } else {
        drawCurve(fcx - 16, hy + 3, 7, -5 * open, 2.0f, COL_EYE);
        drawCurve(fcx + 16, hy + 3, 7, -5 * open, 2.0f, COL_EYE);
      }
      drawBlush(fcx - 34, hy + 8);
      drawBlush(fcx + 34, hy + 8);
      // the quote, sliding up into place
      float slide = 1.0f - min(1.0f, (now - quoteShownAt) / 300.0f);
      drawWrapped(quoteText(currentQuote), 40 + (int)(slide * 10), 124, COL_MOUTH);
      break;
    }

    case CONNECTED:
      drawCurve(lx, ey + 4, 11, -9 * open, 2.4f, COL_EYE);
      drawCurve(rx, ey + 4, 11, -9 * open, 2.4f, COL_EYE);
      drawBlush(fcx - 40, cy + 16);
      drawBlush(fcx + 40, cy + 16);
      drawOpenSmile(fcx, my, 7);
      drawWifiIcon(fcx, 24, 5, COL_EYE);
      drawCaption("Connected!", COL_TEAR);
      break;

    case CLOCK:
      drawClockCard(now, open, bob);
      break;

    case WEATHER:
      drawWeatherCard(now, open, bob);
      break;

    case MORNING:
      drawMorningCard(now, open, bob);
      break;

    case FOCUS:
      drawFocusCard(now, open, bob);
      break;

    case HOLIDAY:
      drawHolidayCard(now, open, bob);
      break;

    case ALARM:
      drawAlarmCard(now, open, bob);
      break;

    case SNOOZED: {
      drawCurve(lx, ey, 10, 5, 1.8f, COL_EYE);
      drawCurve(rx, ey, 10, 5, 1.8f, COL_EYE);
      drawBlush(fcx - 40, cy + 16);
      drawBlush(fcx + 40, cy + 16);
      drawCurve(fcx, my, 4, 2, 1.0f, COL_MOUTH);
      drawZzz(now, rx + 12, ey - 14, 2400, COL_ZZZ);
      char buf[24];
      snprintf(buf, sizeof(buf), "%d more min", ALARM_SNOOZE_MIN);
      drawCaption(buf, COL_ZZZ);
      break;
    }

    case GAME:             // coin flip or dice
      drawGameCard(now, open, bob);
      break;

    case IDLE:
      drawIdle(now, open, bob);
      break;

    case CHEER:            // focus time or break finished
      drawCurve(lx, ey + 4, 11, -9 * open, 2.4f, COL_EYE);
      drawCurve(rx, ey + 4, 11, -9 * open, 2.4f, COL_EYE);
      drawBlush(fcx - 40, cy + 16);
      drawBlush(fcx + 40, cy + 16);
      drawOpenSmile(fcx, my, 7);
      drawCaption(focusCheerText(), COL_SUN);
      break;
  }

  // Birthday cake, unless there's a caption in its place
  bool caption = (expr == THIRSTY || expr == DRANK || expr == CHEER || (expr == NORMAL && weatherIsCold()));
  if (bigFace && !caption) drawHolidayFront(now);

  // Santa hat on the big faces (the cards and "Connected!" have no room for it)
  if ((expr <= DRANK || expr == CHEER) && !clockOnly) {
    float hop = (expr == SURPRISED) ? -6 : 0;      // jumps up when surprised
    drawSantaHat(fcx, bob + hop, expr == ASLEEP);
  }

  // Tiny dim "no WiFi" hint in the corner while the setup hotspot waits
  if (wifiShowOfflineIcon()) {
    drawWifiIcon(118, 12, 3, COL_ZZZ_DIM);
    face.drawLine(111, 3, 125, 13, COL_ZZZ_DIM);
  }

  face.pushSprite(0, 0);
}


// =====================================================
// BLINK  (also used to swap expressions)
// =====================================================

unsigned long nextBlinkAt = 0;
unsigned long blinkStart  = 0;
bool blinking = false;
const unsigned long BLINK_MS = 200;

void startBlink(unsigned long now) {
  blinking = true;
  blinkStart = now;
}

float blinkOpenness(unsigned long now) {
  if (!blinking) return 1.0f;
  float p = (float)(now - blinkStart) / BLINK_MS;
  if (p >= 1.0f) { blinking = false; return 1.0f; }
  if (p >= 0.5f && pendingExpr >= 0) {          // eyes shut: swap expression
    expr = pendingExpr;
    pendingExpr = -1;
  }
  return 1.0f - sinf(p * PI);
}

// Change what's on screen, with a blink in between
void showExpr(int e) {
  if (e == expr && pendingExpr < 0) return;
  pendingExpr = e;
  startBlink(millis());
  Serial.printf("-> %s\n", EXPR_NAMES[e]);
}

void react(int e, unsigned long ms) {
  state = ST_REACTION;
  reactionUntil = millis() + ms;
  showExpr(e);
  playSound(reactionSound(e));
  speakReaction(e);
}


// =====================================================
// FIRST-BOOT INTRO  (tap = next page, long press = skip)
// =====================================================

struct IntroPage {
  const char *line1, *line2, *line3;
  unsigned long ms;
};

const IntroPage INTRO[] = {
  { "Hi, I'm",     "Pebble!",      nullptr, 3500 },
  { "Tap me to",   "change my",    "mood",  3000 },
  { "Hold me for", "a giggle!",    nullptr, 3000 },
  { "I'll remind", "you to drink", "water", 3200 },
  { "Let's be",    "friends!",     nullptr, 3000 },
};
const int NUM_INTRO = sizeof(INTRO) / sizeof(INTRO[0]);

Preferences prefs;
bool introActive = false;
int introPage = 0;
unsigned long introPageStart = 0;

void startIntro(unsigned long now) {
  introActive = true;
  introPage = 0;
  introPageStart = now;
  playSound(SND_HELLO);
  sayIntroPage(0);
}

void finishIntro(unsigned long now) {
  introActive = false;
  prefs.putBool("introSeen", true);
  state = ST_AWAKE;
  expr = NORMAL;
  lastInteraction = now;
  nextWaterAt = now + waterEvery();
  startBlink(now);
  Serial.println("Intro done");
}

void nextIntroPage(unsigned long now) {
  introPage++;
  introPageStart = now;
  if (introPage >= NUM_INTRO) finishIntro(now);
  else { playSound(SND_BIP); sayIntroPage(introPage); }
}

void updateIntro(unsigned long now) {
  if (now - introPageStart >= INTRO[introPage].ms) nextIntroPage(now);
}

void drawIntro(unsigned long now, float open) {
  float t = now / 1000.0f;
  float ey = 28 + sinf(t * 2.0f) * 1.5f;
  const IntroPage &pg = INTRO[introPage];

  face.fillScreen(COL_BG);

  // Little face at the top: open eyes to say hi, happy ^ ^ eyes after that
  if (introPage == 0) {
    drawEye(44, ey, 18, 26, open);
    drawEye(84, ey, 18, 26, open);
    drawBlush(24, ey + 12);
    drawBlush(104, ey + 12);
  } else {
    drawCurve(44, ey + 3, 9, -7 * open, 2.2f, COL_EYE);
    drawCurve(84, ey + 3, 9, -7 * open, 2.2f, COL_EYE);
  }

  // Text slides up into place when a page appears
  float slide = 1.0f - min(1.0f, (now - introPageStart) / 250.0f);
  int ty = 56 + (int)(slide * 10);

  face.setTextDatum(lgfx::top_center);
  face.setTextSize(1);
  face.setTextColor(COL_MOUTH);
  face.setFont(&fonts::FreeSansBold9pt7b);

  if (introPage == 0) {
    face.drawString(pg.line1, FACE_CX, ty);
    face.setFont(&fonts::FreeSansBold12pt7b);
    face.setTextColor(COL_EYE);
    face.drawString(pg.line2, FACE_CX, ty + 20);
  } else {
    if (pg.line1) face.drawString(pg.line1, FACE_CX, ty);
    if (pg.line2) face.drawString(pg.line2, FACE_CX, ty + 19);
    if (pg.line3) face.drawString(pg.line3, FACE_CX, ty + 38);
  }

  face.setFont(&fonts::Font0);
  face.setTextDatum(lgfx::top_left);

  // Page dots
  for (int i = 0; i < NUM_INTRO; i++) {
    int x = FACE_CX + (i - NUM_INTRO / 2) * 10;
    if (i == introPage) face.fillSmoothRoundRect(x - 4, 119, 9, 4, 2, COL_EYE);
    else                face.fillSmoothCircle(x, 121, 2, COL_ZZZ_DIM);
  }

  face.pushSprite(0, 0);
}


// =====================================================
// BEHAVIOUR
// =====================================================

bool touchWasWakeUp = false;   // the touch that wakes Pebble shouldn't also count as a tap

// Taps act instantly, so the first tap of a double tap needs undoing
int prevMood = NORMAL;
unsigned long moodTapAt  = 0;   // when a tap last changed the mood
unsigned long clockTapAt = 0;   // when a tap last closed the clock
unsigned long weatherTapAt = 0; // when a tap last closed the weather

void onPress(unsigned long now) {
  lastInteraction = now;
  touchWasWakeUp = false;
  if (alarmRinging()) return;
  if (introActive || wifiSetupScreenActive()) return;
  idleTouched(now);

  // First touch on a holiday: greeting card
  if (holidayShouldGreet()) {
    touchWasWakeUp = true;
    holidayMarkGreeted();
    react(HOLIDAY, holidayCardMs());
    return;
  }

  // First touch of the morning: say good morning
  if (clockShouldGreet()) {
    touchWasWakeUp = true;
    clockMarkGreeted();
    react(MORNING, 4000);
    return;
  }

  if (state == ST_SLEEPY || state == ST_ASLEEP) {
    touchWasWakeUp = true;
    react(SURPRISED, 1200);          // *gasp* oh hi!
  }
}

// A card or reaction is finished: back to the timer if it's running, otherwise your mood
void backToFace() {
  state = focusActive() ? ST_FOCUS : ST_AWAKE;
  showExpr(focusActive() ? FOCUS : mood);
}

void onTap(unsigned long now) {
  if (alarmRinging()) { alarmSnooze(now, false); return; }
  if (gameShowing()) { gameTap(now); return; }      // flip / roll again
  if (!touchWasWakeUp) soundStop();  // a touch interrupts whatever Pebble is saying (but not its greeting)
  if (introActive) { nextIntroPage(now); return; }
  if (wifiSetupScreenActive()) { wifiDismissSetupScreen(); return; }   // skip setup for now
  if (touchWasWakeUp) return;

  if (state == ST_THIRSTY) {         // "I drank!"
    cupsToday++;
    nextWaterAt = now + waterEvery();
    react(DRANK, 6000);
    clockSaveCups();
    Serial.printf("Water logged: %d cups\n", cupsToday);
  } else if (state == ST_REACTION &&
             (expr == QUOTE || expr == CLOCK || expr == MORNING || expr == WEATHER || expr == CHEER || expr == HOLIDAY)) {
    // dismiss the card
    if (expr == CLOCK)   clockTapAt = now;
    if (expr == WEATHER) weatherTapAt = now;
    backToFace();
  } else if (state == ST_FOCUS) {    // pause / carry on
    focusTogglePause(now);
  } else if (state == ST_AWAKE) {    // next mood
    prevMood = mood;
    moodTapAt = now;
    mood = (mood + 1) % NUM_MOODS;
    showExpr(mood);
    playSound(moodSound(mood));
  }
}

// Built-in quotes come first, then your own from the phone
int quoteCount() { return NUM_QUOTES + numMyQuotes; }
bool quoteLove(int i) { return i < NUM_QUOTES && QUOTES[i].love; }
const char *quoteText(int i) {
  if (i < NUM_QUOTES)   return QUOTES[i].text;
  if (i < quoteCount()) return myQuotes[i - NUM_QUOTES].c_str();
  return "";
}

// Picks quotes in a shuffled order so you don't see repeats until all have shown
int pickQuote() {
  static int order[NUM_QUOTES + MAX_MY_QUOTES];
  static int pos = 0, total = 0;
  static int last = -1;
  if (pos >= total || total != quoteCount()) {      // all shown, or you changed your quotes
    total = quoteCount();
    for (int i = 0; i < total; i++) order[i] = i;
    for (int i = total - 1; i > 0; i--) {
      int j = random(i + 1);
      int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
    }
    if (order[0] == last && total > 1) { order[0] = order[1]; order[1] = last; }
    pos = 0;
  }
  last = order[pos++];
  return last;
}

void showQuote(unsigned long now) {
  currentQuote = pickQuote();
  quoteShownAt = now + BLINK_MS / 2;   // text appears once the blink swaps it in
  react(QUOTE, QUOTE_SHOW_MS);
  nextQuoteAt = now + quoteEvery();
  Serial.printf("Quote: %s\n", quoteText(currentQuote));
}

void onDoubleTap(unsigned long now) {
  if (alarmRinging()) { alarmSnooze(now, false); return; }
  if (alarmJustTouched(now)) return;
  if (gameShowing()) { onTap(now); return; }
  soundStop();
  // Screens where a double tap should just act like a tap
  if (introActive || wifiSetupScreenActive() || state == ST_THIRSTY || focusActive()) { onTap(now); return; }

  // Face -> double tap -> clock -> double tap -> weather -> double tap -> face

  // The first tap closed the weather: keep it closed
  if (now - weatherTapAt < 1500) return;

  // The first tap closed the clock: go on to the weather
  if (now - clockTapAt < 1500) {
    react(WEATHER, WEATHER_SHOW_MS);
    return;
  }

  // The first tap changed the mood: undo that, then show the clock
  if (now - moodTapAt < 1500) {
    mood = prevMood;
    moodTapAt = 0;
  }

  if (state == ST_REACTION && expr == CLOCK) {
    react(WEATHER, WEATHER_SHOW_MS);
  } else if (state == ST_REACTION && expr == WEATHER) {
    state = ST_AWAKE;
    showExpr(mood);
  } else if (state == ST_AWAKE || state == ST_REACTION) {
    react(CLOCK, CLOCK_SHOW_MS);
  }
}

void onTripleTap(unsigned long now) {
  if (alarmRinging()) { alarmSnooze(now, false); return; }
  if (alarmJustTouched(now)) return;
  if (introActive || wifiSetupScreenActive() || state == ST_THIRSTY || focusActive() || gameShowing()) { onTap(now); return; }
  focusStart(now);
}

// Coin flip / dice
void onQuadTap(unsigned long now) {
  if (alarmRinging()) { alarmSnooze(now, false); return; }
  if (alarmJustTouched(now)) return;
  gameStart(now);
}

// After a third tap: could a fourth one mean something here? Then wait for it.
bool quadTapPossible(unsigned long now) {
  return !(alarmRinging() || alarmJustTouched(now) || introActive || wifiSetupScreenActive() ||
           state == ST_THIRSTY || focusActive() || gameShowing());
}

void onLongPress(unsigned long now) {
  if (alarmRinging() || alarmSnoozing()) { alarmStop(now); return; }
  if (introActive) { finishIntro(now); return; }   // skip the intro
  if (touchWasWakeUp) return;
  if (gameShowing()) { gameSwap(now); return; }    // coin <-> dice

  if (state == ST_THIRSTY) {         // snooze the reminder
    nextWaterAt = now + waterSnooze();
    state = ST_AWAKE;
    showExpr(mood);
    playSound(SND_SNOOZE);
    sayClip(V_SNOOZE);
    Serial.println("Water reminder snoozed");
  } else if (state == ST_FOCUS) {
    focusStop(now);
  } else if (state == ST_AWAKE) {    // tickle!
    react(GIGGLE, 1600);
  }
}

void updateBehaviour(unsigned long now) {
  // Reaction finished -> back to your mood
  if (state == ST_REACTION && now >= reactionUntil) {
    if (expr != QUOTE) lastInteraction = now;   // a quote on its own doesn't count as you being here
    backToFace();
  }

  // Water reminder (wakes Pebble up if it's sleeping)
  if (now >= nextWaterAt && state != ST_THIRSTY && state != ST_REACTION && state != ST_FOCUS && state != ST_ALARM && !isQuietHours()) {
    state = ST_THIRSTY;
    showExpr(THIRSTY);
    nextThirstySoundAt = now;            // chime right away...
    waterSpoken = false;
  }
  if (state == ST_THIRSTY && isQuietHours()) {   // bedtime: hide it, remind again in the morning
    state = ST_AWAKE;
    showExpr(mood);
  }
  if (state == ST_THIRSTY && now >= nextThirstySoundAt) {
    playSound(SND_WATER);
    if (!waterSpoken) { sayClip(V_WATER); waterSpoken = true; }   // say it the first time
    nextThirstySoundAt = now + 2UL * 60 * 1000;   // ...and every 2 min until you drink
  }

  // Uplifting quote — only while awake, so it doesn't talk to an empty room
  if (now >= nextQuoteAt && state == ST_AWAKE && !isQuietHours()) {
    showQuote(now);
  }

  idleLoop(now);

  // Getting bored...
  unsigned long idle = now - lastInteraction;
  if (state == ST_AWAKE && idle > sleepyAfter()) {
    state = ST_SLEEPY;
    showExpr(SLEEPY);
    playSound(SND_YAWN);
  }
  if (state == ST_SLEEPY && idle > asleepAfter()) {
    state = ST_ASLEEP;
    showExpr(ASLEEP);
  }
}


// =====================================================
// TOUCH  (tap = short touch, long press = hold 0.7 s)
// =====================================================

bool lastTouch = false;
unsigned long lastTouchChange = 0;
unsigned long pressStart = 0;
bool longFired = false;
bool settingsFired = false;
bool tapPending = false;          // waiting to see if a second tap follows
bool secondTap = false;           // the current touch is the 2nd tap of a double tap
bool doublePending = false;       // waiting to see if a third tap follows
bool thirdTap = false;            // the current touch is the 3rd tap of a triple tap
bool triplePending = false;       // waiting to see if a fourth tap follows
bool fourthTap = false;           // the current touch is the 4th tap
unsigned long lastTapAt = 0;

// Raw reading must stay the same this long before we believe it.
// Filters out electrical blips (e.g. from WiFi) that look like tiny touches.
const unsigned long TOUCH_STABLE_MS = 40;
bool rawTouch = false;
unsigned long rawChangedAt = 0;

bool touchBlocked = false;

void handleTouch(unsigned long now) {
  // While WiFi is briefly on, the sensor may fire by itself: ignore it
  if (WIFI_ENABLED && wifiBusy()) {
    touchBlocked = true;
    tapPending = doublePending = triplePending = false;
    secondTap = thirdTap = fourthTap = false;
    return;
  }
  if (touchBlocked) {
    // Radio just went off: wait until the sensor reads "not touched" again
    if (digitalRead(TOUCH_PIN) == HIGH) return;
    touchBlocked = false;
    lastTouch = false;
    rawTouch = false;
    rawChangedAt = now;
  }

  bool raw = digitalRead(TOUCH_PIN) == HIGH;
  if (raw != rawTouch) {
    rawTouch = raw;
    rawChangedAt = now;
  }
  bool touched = (now - rawChangedAt >= TOUCH_STABLE_MS) ? rawTouch : lastTouch;

  if (touched != lastTouch) {
    // Debug: what the sensor itself is doing
    if (touched) Serial.println("[sensor] ON");
    else         Serial.printf("[sensor] OFF after %lu ms\n", now - pressStart);
    lastTouchChange = now;
    lastTouch = touched;
    if (touched) {
      pressStart = now;
      longFired = false;
      settingsFired = false;
      // Finger came back quickly after a tap: this is the second tap
      secondTap = tapPending && (now - lastTapAt <= DOUBLE_TAP_MS);
      thirdTap = doublePending && (now - lastTapAt <= DOUBLE_TAP_MS);
      fourthTap = triplePending && (now - lastTapAt <= DOUBLE_TAP_MS);
      tapPending = doublePending = triplePending = false;
      onPress(now);
    } else if (!longFired) {
      if (fourthTap) {
        fourthTap = false;
        Serial.println("[touch] four taps");
        onQuadTap(now);
      } else if (thirdTap) {
        thirdTap = false;
        if (quadTapPossible(now)) {
          triplePending = true;     // a fourth tap may follow
          lastTapAt = now;
          soundStop();              // the double tap before this may be reading out the time
        } else {
          Serial.println("[touch] triple tap");
          onTripleTap(now);
        }
      } else if (secondTap) {
        secondTap = false;
        tapPending = false;
        doublePending = true;       // a third tap may follow
        lastTapAt = now;
        Serial.println("[touch] double tap");
        onDoubleTap(now);
      } else {
        // React right away; if a second tap follows, onDoubleTap undoes this
        tapPending = true;
        lastTapAt = now;
        Serial.println("[touch] tap");
        onTap(now);
      }
    }
  }

  // No fourth tap came: it was a triple tap
  if (triplePending && !lastTouch && now - lastTapAt > DOUBLE_TAP_MS) {
    triplePending = false;
    Serial.println("[touch] triple tap");
    if (!alarmRinging()) onTripleTap(now);
  }

  if (lastTouch && !longFired && now - pressStart >= LONG_PRESS_MS) {
    longFired = true;
    tapPending = false;
    secondTap = thirdTap = fourthTap = false;
    Serial.println("[touch] long press");
    if (alarmRinging() || alarmSnoozing()) settingsFired = true;   // holding a bit long shouldn't open settings
    onLongPress(now);
  }

  // Hold for 3 s: settings page for your phone
  if (lastTouch && !settingsFired && now - pressStart >= SETTINGS_HOLD_MS) {
    settingsFired = true;
    settingsOpen(now);
  }
}


// =====================================================
// SETUP / LOOP
// =====================================================

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(TOUCH_PIN, INPUT_PULLDOWN);   // reads 'not touched' if the wire comes loose

  lcd.init();
  lcd.setRotation(1);   // use 3 if upside down

  face.setColorDepth(16);
  face.setPsram(false);
  if (!face.createSprite(lcd.width(), lcd.height())) {
    Serial.println("Sprite alloc failed!");
  }

  prefs.begin("pebble", false);
  settingsLoad();   // what you saved on your phone

  randomSeed(esp_random());
  unsigned long now = millis();
  nextBlinkAt     = now + 2000;
  lastInteraction = now;
  nextWaterAt     = now + waterEvery();
  nextQuoteAt     = now + quoteEvery();

  soundSetup();     // speaker (runs on the second core)

  if (ALWAYS_SHOW_INTRO || !prefs.getBool("introSeen", false)) {
    startIntro(now);
  }

  if (WIFI_ENABLED) wifiSetup(now);   // connects, or opens the "Pebble-Setup" hotspot
  else Serial.println("WiFi is OFF (WIFI_ENABLED false)");

  Serial.printf("Pebble awake! Screen is %d x %d%s\n",
                (int)lcd.width(), (int)lcd.height(), cfgDemo ? "  (DEMO MODE)" : "");
}

unsigned long lastFrame = 0;

void loop() {
  unsigned long now = millis();
  handleTouch(now);
  if (WIFI_ENABLED) wifiLoop(now);
  settingsLoop(now);
  clockLoop(now);
  alarmLoop(now);
  focusLoop(now);
  if (introActive)                  updateIntro(now);
  else if (alarmRinging() || (!wifiSetupScreenActive() && !settingsActive())) updateBehaviour(now);

  // Natural blinking (not with eyes already closed)
  if (!blinking && now >= nextBlinkAt) {
    bool eyesClosed = (expr == SLEEPY || expr == ASLEEP || expr == GIGGLE);
    if (!eyesClosed) startBlink(now);
    nextBlinkAt = now + random(2500, 6000);
  }

  // ~30 fps
  if (now - lastFrame >= 33) {
    lastFrame = now;
    float open = blinkOpenness(now);
    if (introActive)                  drawIntro(now, open);
    else if (alarmRinging())          drawFace(now, open);
    else if (wifiSetupScreenActive()) drawSetupScreen(now, open);
    else if (settingsActive())        drawSettingsScreen(now, open);
    else                              drawFace(now, open);
  }
}
