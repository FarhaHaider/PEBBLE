// =====================================================
// IDLE MOMENTS — little things Pebble does by itself while awake
//
//   looks around, yawns, sneezes, hums a tune, watches a butterfly
//
// Any touch stops the moment and works as usual. They don't count as you
// being here, so Pebble still gets sleepy on time.
// Settings (IDLE_MOMENTS, IDLE_SOUNDS, idleEvery) are at the top of pebble.
// =====================================================

enum IdleKind { IDLE_LOOK, IDLE_YAWN, IDLE_SNEEZE, IDLE_HUM, IDLE_BUTTERFLY, NUM_IDLE };
const char *IDLE_NAMES[] = { "looking around", "yawn", "sneeze", "humming", "butterfly" };
const unsigned long IDLE_MS[] = { 3800, 3000, 3000, 4200, 6500 };   // how long each one lasts

bool idleOn = false;
int  idleKind = -1;
unsigned long idleStartedAt = 0;
unsigned long nextIdleAt = 0;


// Next moment in about idleEvery() (a bit random, so it feels natural)
void idlePlanNext(unsigned long now) {
  nextIdleAt = now + random(idleEvery() * 7 / 10, idleEvery() * 13 / 10);
}

void idleStart(unsigned long now, int kind) {
  idleOn = true;
  idleKind = kind;
  idleStartedAt = now + BLINK_MS / 2;    // starts once the blink swaps it in
  showExpr(IDLE);
  Serial.printf("Idle: %s\n", IDLE_NAMES[kind]);

  if (!cfgIdleSounds || isQuietHours()) return;
  if (kind == IDLE_YAWN)   playSound(SND_YAWN);
  if (kind == IDLE_SNEEZE) playSound(SND_SNEEZE);
  if (kind == IDLE_HUM)    playSound(SND_HUM);
}


// ---------- Called from the main sketch ----------

// You touched Pebble: stop, and leave it alone for a while
void idleTouched(unsigned long now) {
  idlePlanNext(now);
  if (!idleOn) return;
  idleOn = false;
  if (state == ST_AWAKE) showExpr(mood);
}

void idleLoop(unsigned long now) {
  if (!IDLE_MOMENTS) return;

  // Something else is showing (quote, water, timer, sleep...)
  if (state != ST_AWAKE) {
    idleOn = false;
    idlePlanNext(now);
    return;
  }

  if (idleOn) {
    if (now - idleStartedAt < IDLE_MS[idleKind] || now < idleStartedAt) return;
    idleOn = false;
    showExpr(mood);
    idlePlanNext(now);
  } else if (now >= nextIdleAt && mood != SLEEPY && mood != SAD) {
    int kind = random(NUM_IDLE - 1);       // never the same one twice in a row
    if (kind >= idleKind && idleKind >= 0) kind++;
    idleStart(now, kind);
  }
}


// ---------- Drawing ----------

// 0 -> 1 smoothly while t goes from a to b
float easeBetween(float t, float a, float b) {
  float p = constrain((t - a) / (b - a), 0.0f, 1.0f);
  return p * p * (3 - 2 * p);
}

void drawMusicNote(float x, float y, uint16_t col) {
  face.fillSmoothCircle(x, y, 2.8f, col);
  face.drawWideLine(x + 2.2f, y, x + 2.2f, y - 10, 0.7f, col);
  face.drawWideLine(x + 2.2f, y - 10, x + 6, y - 7, 0.9f, col);
}

void drawButterfly(float x, float y, float flap) {      // flap: 0 = wings closed, 1 = open
  float w = 1.5f + 3.5f * flap;
  face.fillSmoothCircle(x - w, y - 2.5f, 3.6f, COL_HEART);
  face.fillSmoothCircle(x + w, y - 2.5f, 3.6f, COL_HEART);
  face.fillSmoothCircle(x - w * 0.8f, y + 2.5f, 2.6f, COL_SUN);
  face.fillSmoothCircle(x + w * 0.8f, y + 2.5f, 2.6f, COL_SUN);
  face.drawWideLine(x, y - 4, x, y + 4, 0.9f, COL_SPARKLE);
}

void drawIdle(unsigned long now, float open, float bob) {
  float e = now > idleStartedAt ? (now - idleStartedAt) / 1000.0f : 0;   // seconds so far
  float fx = FACE_CX, cy = FACE_CY + bob, ey = cy - 6;
  float hatX = 0, hatY = 0;              // the Santa hat moves along with the head

  switch (idleKind) {

    case IDLE_LOOK: {        // left... right... back to you
      float dx = -10 * easeBetween(e, 0.2f, 0.5f) + 20 * easeBetween(e, 1.5f, 1.9f) - 10 * easeBetween(e, 3.0f, 3.4f);
      drawEye(fx - EYE_GAP + dx, ey, EYE_W, EYE_H, open);
      drawEye(fx + EYE_GAP + dx, ey, EYE_W, EYE_H, open);
      drawBlush(fx - 40 + dx * 0.5f, cy + 18);
      drawBlush(fx + 40 + dx * 0.5f, cy + 18);
      drawSmile(fx + dx * 0.7f, cy + 20);
      hatX = dx * 0.5f;
      break;
    }

    case IDLE_YAWN: {        // big sleepy yawn, then a tiny tear
      float m = easeBetween(e, 0.2f, 0.9f) - easeBetween(e, 1.8f, 2.4f);
      drawCurve(fx - EYE_GAP, ey, 10, 5 - 9 * m, 1.8f, COL_EYE);
      drawCurve(fx + EYE_GAP, ey, 10, 5 - 9 * m, 1.8f, COL_EYE);
      drawBlush(fx - 40, cy + 18);
      drawBlush(fx + 40, cy + 18);
      int w = 8 + (int)(8 * m), h = 4 + (int)(18 * m);
      face.fillSmoothRoundRect((int)fx - w / 2, (int)cy + 18, w, h, min(w, h) / 2, COL_MOUTH);
      if (e > 1.2f) drawTear(fx + EYE_GAP + 13, ey + 6);
      break;
    }

    case IDLE_SNEEZE: {      // ah... ahh... CHOO!
      if (e < 1.2f) {
        float up = easeBetween(e, 0.0f, 0.3f) * 3 + easeBetween(e, 0.6f, 1.0f) * 4;   // leaning back
        drawCurve(fx - EYE_GAP, ey - up, 10, -3, 2.0f, COL_EYE);
        drawCurve(fx + EYE_GAP, ey - up, 10, -3, 2.0f, COL_EYE);
        drawBlush(fx - 40, cy + 18 - up);
        drawBlush(fx + 40, cy + 18 - up);
        face.fillSmoothCircle(fx, cy + 21 - up, 2.5f + up * 0.4f, COL_MOUTH);
        hatY = -up;
      } else if (e < 1.8f) {
        float p = (e - 1.2f) / 0.6f;
        float dn = 8 * (1 - p);                                      // head jerks down
        for (int s = -1; s <= 1; s += 2) {                           // squeezed > < eyes
          float x = fx + s * EYE_GAP, y = ey + dn;
          face.drawWideLine(x + s * 8, y - 7, x - s * 6, y, 2.0f, COL_EYE);
          face.drawWideLine(x + s * 8, y + 7, x - s * 6, y, 2.0f, COL_EYE);
        }
        drawBlush(fx - 40, cy + 18 + dn);
        drawBlush(fx + 40, cy + 18 + dn);
        face.fillSmoothCircle(fx, cy + 20 + dn, 4, COL_MOUTH);
        hatY = dn;
        for (int i = -2; i <= 2; i++) {                              // achoo!
          float r = 2.2f * (1 - p);
          if (r > 0.3f) face.fillSmoothCircle(fx + i * (5 + p * 14), cy + 34 + p * (22 - 4 * abs(i)), r, COL_TEAR);
        }
      } else {                                                       // phew, a bit dazed
        float dx = sinf((e - 1.8f) * 9) * 3 * (1 - easeBetween(e, 1.8f, 2.8f));
        drawEye(fx - EYE_GAP + dx, ey, EYE_W, EYE_H, open);
        drawEye(fx + EYE_GAP + dx, ey, EYE_W, EYE_H, open);
        drawBlush(fx - 40, cy + 18);
        drawBlush(fx + 40, cy + 18);
        drawSmile(fx, cy + 20);
      }
      break;
    }

    case IDLE_HUM: {         // swaying with little notes
      fx += sinf(e * 3.0f) * 4;
      drawCurve(fx - EYE_GAP, ey + 2, 11, -7, 2.2f, COL_EYE);
      drawCurve(fx + EYE_GAP, ey + 2, 11, -7, 2.2f, COL_EYE);
      drawBlush(fx - 40, cy + 16);
      drawBlush(fx + 40, cy + 16);
      drawSmile(fx, cy + 19);
      for (int i = 0; i < 2; i++) {
        float p = fmodf(e / 2.0f + i * 0.5f, 1.0f);
        drawMusicNote((i ? 104 : 16) + sinf(e * 4 + i) * 3, 40 - p * 26, i ? COL_SUN : COL_ZZZ);
      }
      break;
    }

    case IDLE_BUTTERFLY: {   // eyes follow it across the screen
      float p = e / 6.5f;
      float bx = -12 + p * 152;
      float by = 20 + sinf(e * 2.6f) * 8;
      float dx = constrain((bx - 64) / 64, -1.0f, 1.0f) * 9;
      float dy = (by - 20) * 0.2f - 1;
      drawEye(64 - EYE_GAP + dx, ey + 6 + dy, EYE_W, EYE_H, open);
      drawEye(64 + EYE_GAP + dx, ey + 6 + dy, EYE_W, EYE_H, open);
      drawBlush(24 + dx * 0.5f, cy + 24);
      drawBlush(104 + dx * 0.5f, cy + 24);
      drawOpenSmile((int)(64 + dx * 0.7f), cy + 27, 5);
      drawSantaHat(64 + dx * 0.5f, bob + 4, false);        // hat first: the butterfly flies in front
      drawButterfly(bx, by, 0.5f + 0.5f * sinf(e * 22));
      return;
    }
  }
  drawSantaHat(fx + hatX, bob + hatY, false);
}
