// =====================================================
// FOCUS TIMER — work for a while, then take a short break
//
//   triple tap      = start
//   tap             = pause / carry on
//   hold            = stop the timer
//
// Quotes and water reminders wait until the timer is finished.
// Settings (FOCUS_MIN, BREAK_MIN) are at the top of pebble, or on the phone page.
// =====================================================

enum FocusPhase { PH_OFF, PH_WORK, PH_BREAK };

int  focusPhase  = PH_OFF;
bool focusPaused = false;
unsigned long focusStartedAt = 0;    // when this phase started (moved along after a pause)
unsigned long focusPausedAt  = 0;
const unsigned long FOCUS_MAX_PAUSE = 30UL * 60 * 1000;   // forgotten on pause: switch off


bool focusActive() { return focusPhase != PH_OFF; }

unsigned long focusLength() { return focusPhase == PH_BREAK ? breakTime() : focusTime(); }

unsigned long focusElapsed(unsigned long now) {
  unsigned long e = (focusPaused ? focusPausedAt : now) - focusStartedAt;
  return min(e, focusLength());
}


// ---------- Called from the main sketch ----------

void focusStart(unsigned long now) {
  soundStop();                       // the double tap before this may be reading out the time
  focusPhase = PH_WORK;
  focusPaused = false;
  focusStartedAt = now;
  state = ST_FOCUS;
  showExpr(FOCUS);
  playSound(SND_FOCUS);
  sayClip(V_FOCUS_START);
  Serial.printf("Focus timer started (%lu s)\n", focusTime() / 1000);
}

void focusStop(unsigned long now) {
  focusPhase = PH_OFF;
  focusPaused = false;
  lastInteraction = now;
  state = ST_AWAKE;
  showExpr(mood);
  playSound(SND_SNOOZE);
  Serial.println("Focus timer stopped");
}

void focusTogglePause(unsigned long now) {
  if (focusPaused) focusStartedAt += now - focusPausedAt;   // don't count the pause
  else             focusPausedAt = now;
  focusPaused = !focusPaused;
  playSound(SND_BIP);
  Serial.println(focusPaused ? "Focus timer paused" : "Focus timer running");
}

void focusLoop(unsigned long now) {
  if (!focusActive() || alarmRinging()) return;
  if (focusPaused) {
    if (now - focusPausedAt > FOCUS_MAX_PAUSE) focusStop(now);
    return;
  }
  if (now - focusStartedAt < focusLength()) return;

  if (focusPhase == PH_WORK) {       // well done! the break starts right away
    focusPhase = PH_BREAK;
    focusStartedAt = now;
    Serial.println("Focus done, break started");
  } else {
    focusPhase = PH_OFF;
    Serial.println("Break over");
  }
  react(CHEER, 5000);
}

// What Pebble shows and says when a phase ends
const char *focusCheerText() { return focusActive() ? "Great job!" : "Break's over!"; }
int focusCheerClip()         { return focusActive() ? V_FOCUS_DONE : V_BREAK_OVER; }


// ---------- Drawing ----------

void drawFocusCard(unsigned long now, float open, float bob) {
  bool onBreak = (focusPhase == PH_BREAK);
  uint16_t col = onBreak ? COL_SUN : COL_EYE;
  float hy = 28 + bob;

  // little face on top
  if (focusPaused) {
    drawCurve(46, hy, 8, 4, 1.6f, COL_EYE);            // eyes closed, waiting
    drawCurve(82, hy, 8, 4, 1.6f, COL_EYE);
  } else if (onBreak) {
    drawCurve(46, hy + 3, 8, -6 * open, 2.0f, COL_EYE);   // happy ^ ^
    drawCurve(82, hy + 3, 8, -6 * open, 2.0f, COL_EYE);
  } else {
    for (int x = 46; x <= 82; x += 36) {
      float h = max(3.0f, 20 * open);
      face.fillSmoothRoundRect(x - 8, (int)(hy - h / 2), 16, (int)h, min(8, (int)h / 2), COL_EYE);
      if (open > 0.6f) {
        face.fillSmoothCircle(x + 3, hy - 4, 2.8f, COL_SPARKLE);
        face.fillSmoothCircle(x - 3, hy + 5, 1.3f, COL_SPARKLE);
      }
    }
    face.drawWideLine(40, hy - 15, 51, hy - 14, 1.2f, COL_EYE);   // concentrating brows
    face.drawWideLine(88, hy - 15, 77, hy - 14, 1.2f, COL_EYE);
  }
  drawBlush(26, hy + 12);
  drawBlush(102, hy + 12);
  drawCurve(64, hy + 11, 4, 2.5f, 1.0f, COL_MOUTH);

  // time left, rounded up so it ends at 0:00
  unsigned long gone = focusElapsed(now), total = focusLength();
  unsigned long secs = (total - gone + 999) / 1000;
  char left[12];
  snprintf(left, sizeof(left), "%lu:%02lu", secs / 60, secs % 60);
  face.setTextSize(1);
  face.setTextDatum(lgfx::top_center);
  face.setFont(&fonts::FreeSansBold18pt7b);
  face.setTextColor(focusPaused ? COL_ZZZ : COL_MOUTH);
  face.drawString(left, FACE_CX, 54);

  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextColor(focusPaused ? COL_ZZZ : col);
  face.drawString(focusPaused ? "paused" : onBreak ? "break" : "focus", FACE_CX, 90);
  face.setFont(&fonts::Font0);
  face.setTextDatum(lgfx::top_left);

  // progress bar
  const int barX = 14, barY = 114, barW = 100, barH = 6;
  face.fillSmoothRoundRect(barX, barY, barW, barH, 3, COL_ZZZ_DIM);
  int w = barW * ((float)gone / total);
  if (w >= barH) face.fillSmoothRoundRect(barX, barY, w, barH, 3, col);
}
