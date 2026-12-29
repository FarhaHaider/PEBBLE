// =====================================================
// ALARM — wakes you with a tune, "Good morning!" and the weather
//
//   tap   = snooze
//   hold  = stop (also while it's snoozing)
//
// Set it on the phone settings page. It starts softly and gets louder, has its
// own volume, and rings during quiet hours too.
// Pebble needs WiFi after being unplugged, to learn the time again.
// =====================================================

enum AlarmPhase { AL_OFF, AL_RINGING, AL_SNOOZING };

const unsigned long ALARM_SNOOZE_MS = ALARM_SNOOZE_MIN * 60000UL;
const unsigned long ALARM_RING_MS   = 5UL * 60 * 1000;    // nobody there? snooze by itself...
const int ALARM_MAX_ALONE = 3;                            // ...this many times, then give up
const unsigned long ALARM_REPEAT_MS = 4000;               // the tune repeats this often

int alarmPhase = AL_OFF;
unsigned long alarmSince    = 0;     // when it started ringing or snoozing
unsigned long alarmNextTune = 0;
unsigned long alarmTouchAt  = 0;     // last snooze or stop
bool alarmTouched = false;
int  alarmTunes = 0, alarmAlone = 0;
long alarmLastRang = -1;             // day and minute, so it rings only once


bool alarmRinging()  { return alarmPhase == AL_RINGING; }
bool alarmSnoozing() { return alarmPhase == AL_SNOOZING; }

// Sleepy extra taps right after snoozing or stopping shouldn't start other things
bool alarmJustTouched(unsigned long now) { return alarmTouched && now - alarmTouchAt < 3000; }

// Soft at first, full volume after 20 seconds
float alarmVolume() {
  float p = min(1.0f, (millis() - alarmSince) / 20000.0f);
  return cfgAlarmVolume * (0.3f + 0.7f * p);
}

// The good-morning message after stopping isn't made quieter by quiet hours
bool alarmGreeting() { return alarmTouched && alarmPhase == AL_OFF && millis() - alarmTouchAt < 20000; }

bool alarmToday(const struct tm &t) {
  bool weekend = (t.tm_wday == 0 || t.tm_wday == 6);
  if (cfgAlarmDays == 1) return !weekend;
  if (cfgAlarmDays == 2) return weekend;
  return true;
}


// ---------- Ring, snooze, stop ----------

void alarmRing(unsigned long now) {
  settingsClose(now);                // touch is ignored while settings or a WiFi check run
  wifiMakeQuiet(now);
  soundStop();
  alarmPhase = AL_RINGING;
  alarmSince = now;
  alarmNextTune = now;
  alarmTunes = 0;
  Serial.println("Alarm!");
}

void alarmSnooze(unsigned long now, bool alone) {
  soundStop();
  alarmPhase = AL_SNOOZING;
  alarmSince = now;
  alarmAlone = alone ? alarmAlone + 1 : 0;
  if (!alone) { alarmTouched = true; alarmTouchAt = now; }
  react(SNOOZED, 4000);
  Serial.printf("Alarm snoozed for %d min\n", ALARM_SNOOZE_MIN);
}

void alarmStop(unsigned long now) {
  soundStop();
  alarmPhase = AL_OFF;
  alarmAlone = 0;
  alarmTouched = true;
  alarmTouchAt = now;
  Serial.println("Alarm stopped");

  struct tm t;
  if (nowTm(t) && t.tm_hour < 12) {
    clockMarkGreeted();              // so the next touch doesn't say it again
    react(MORNING, 9000);
  } else {
    react(CLOCK, CLOCK_SHOW_MS);
  }
}


// ---------- Called from the main sketch ----------

void alarmLoop(unsigned long now) {
  if (!cfgAlarmOn) {                 // switched off on the phone
    if (alarmRinging()) backToFace();
    alarmPhase = AL_OFF;
    return;
  }

  // Is it time?
  struct tm t;
  if (!introActive && nowTm(t) && t.tm_hour * 60 + t.tm_min == cfgAlarmTime && alarmToday(t)) {
    long key = t.tm_yday * 1440L + cfgAlarmTime;
    if (key != alarmLastRang) {
      alarmLastRang = key;
      alarmAlone = 0;
      alarmRing(now);
    }
  }

  if (alarmSnoozing() && now - alarmSince >= ALARM_SNOOZE_MS) alarmRing(now);
  if (!alarmRinging()) return;

  if (state != ST_ALARM) {           // nothing may cover a ringing alarm
    state = ST_ALARM;
    showExpr(ALARM);
  }
  if (now >= alarmNextTune) {
    alarmNextTune = now + ALARM_REPEAT_MS;
    playSound(SND_ALARM);
    if (alarmTunes % 4 == 1 && nowTm(t) && t.tm_hour < 12) sayClip(V_ALARM);
    alarmTunes++;
  }
  if (now - alarmSince >= ALARM_RING_MS) {
    if (alarmAlone >= ALARM_MAX_ALONE) {
      Serial.println("Nobody here: alarm gives up");
      soundStop();
      alarmPhase = AL_OFF;
      lastInteraction = now;
      backToFace();
    } else {
      alarmSnooze(now, true);
    }
  }
}


// ---------- Drawing ----------

void drawAlarmCard(unsigned long now, float open, float bob) {
  float t = now / 1000.0f;
  bool shake = fmodf(t, 2.0f) < 1.1f;                 // rattles like an old alarm clock
  float fx = FACE_CX + (shake ? sinf(t * 45) * 2 : 0);
  float hy = 26 + bob;

  drawSun(14, 14, 6, t);
  drawSun(114, 14, 6, t);
  drawCurve(fx - 18, hy + 3, 9, -7 * open, 2.2f, COL_EYE);
  drawCurve(fx + 18, hy + 3, 9, -7 * open, 2.2f, COL_EYE);
  drawBlush(fx - 36, hy + 10);
  drawBlush(fx + 36, hy + 10);
  drawOpenSmile((int)fx, (int)(hy + 11), 5);

  struct tm tt;
  char hhmm[8] = "";
  const char *ampm = "";
  if (nowTm(tt)) formatTime(tt, hhmm, sizeof(hhmm), &ampm);
  face.setTextSize(1);
  face.setTextDatum(lgfx::top_center);
  face.setFont(&fonts::FreeSansBold18pt7b);
  face.setTextColor(fmodf(t, 1.0f) < 0.6f ? COL_MOUTH : COL_SUN);
  face.drawString(hhmm, FACE_CX, 50);

  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextColor(COL_EYE);
  face.drawString("tap: snooze", FACE_CX, 87);
  face.setTextColor(COL_ZZZ);
  face.drawString("hold: stop", FACE_CX, 106);
  face.setFont(&fonts::Font0);
  face.setTextDatum(lgfx::top_left);
}

// One line at the bottom of the clock screen, e.g. "alarm 7:30 AM"
void drawAlarmLine() {
  if (!cfgAlarmOn) return;
  struct tm a = {};
  a.tm_hour = cfgAlarmTime / 60;
  a.tm_min  = cfgAlarmTime % 60;
  char hhmm[8];
  const char *ampm;
  formatTime(a, hhmm, sizeof(hhmm), &ampm);
  String s = String("alarm ") + hhmm + " " + ampm;
  face.setFont(&fonts::Font0);
  face.setTextSize(1);
  face.setTextDatum(lgfx::top_center);
  face.setTextColor(COL_SUN);
  face.drawString(s, FACE_CX, 117);
  face.setTextDatum(lgfx::top_left);
}
