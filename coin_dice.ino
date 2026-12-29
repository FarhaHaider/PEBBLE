// =====================================================
// COIN AND DICE — for quick decisions
//
//   four quick taps = flip a coin (or roll the dice, if you used that last)
//   tap             = again
//   hold            = swap between coin and dice
//
// Closes by itself a few seconds after the result.
// =====================================================

const unsigned long GAME_ROLL_MS = 1500;    // flipping / rolling
const unsigned long GAME_SHOW_MS = 8000;    // how long the result stays up

bool gameDice = false;                      // false = coin, true = dice
int  gameResult = 0;                        // coin: 0 heads, 1 tails.  dice: 1 to 6
unsigned long gameStartedAt = 0;

const uint16_t COL_COIN_EDGE = lgfx::color565(205, 140,  40);
const uint16_t COL_COIN_FACE = lgfx::color565(120,  70,  20);


// ---------- Called from the main sketch ----------

bool gameShowing() {
  return state == ST_REACTION && (pendingExpr >= 0 ? pendingExpr : expr) == GAME;
}

bool gameRolling(unsigned long now) { return now - gameStartedAt < GAME_ROLL_MS; }

void gameStart(unsigned long now) {
  soundStop();
  gameStartedAt = now;
  gameResult = gameDice ? random(6) + 1 : random(2);     // decided now, shown after the roll
  react(GAME, GAME_ROLL_MS + GAME_SHOW_MS);
  if (gameDice) Serial.printf("Dice: %d\n", gameResult);
  else          Serial.printf("Coin: %s\n", gameResult ? "tails" : "heads");
}

void gameTap(unsigned long now) {
  if (!gameRolling(now)) gameStart(now);    // no changing your mind halfway :)
}

void gameSwap(unsigned long now) {
  gameDice = !gameDice;
  gameStart(now);
}

int gameSound() { return gameDice ? SND_DICE : SND_COIN; }
int gameClip()  { return gameDice ? V_NUM_0 + gameResult : gameResult ? V_TAILS : V_HEADS; }


// ---------- Drawing ----------

// turn = angle of the flip: 0 shows heads, PI shows tails, halfway you see the edge
void drawCoin(float x, float y, float r, float turn) {
  float c = cosf(turn);
  float flat = fabsf(c);
  if (flat < 0.97f) {                                     // spinning
    int h = max(2, (int)(r * flat));
    face.fillEllipse((int)x, (int)y + 2, (int)r, h, COL_COIN_EDGE);
    face.fillEllipse((int)x, (int)y, (int)r, h, COL_SUN);
    return;
  }
  face.fillSmoothCircle(x, y, r, COL_COIN_EDGE);
  face.fillSmoothCircle(x, y, r - 3, COL_SUN);
  if (c > 0) {                                            // heads: Pebble's face
    face.fillSmoothRoundRect((int)x - 10, (int)y - 9, 6, 10, 3, COL_COIN_FACE);
    face.fillSmoothRoundRect((int)x + 5,  (int)y - 9, 6, 10, 3, COL_COIN_FACE);
    drawCurve(x, y + 6, 5, 4, 1.2f, COL_COIN_FACE);
  } else {                                                // tails: a heart
    drawHeart(x, y - 1, 10, COL_HEART);
  }
}

void drawDie(float x, float y, float angle, int value) {
  const float half = 21, r = 6;
  float c = cosf(angle), s = sinf(angle);

  if (fabsf(angle) < 0.02f) {
    face.fillSmoothRoundRect((int)(x - half), (int)(y - half), 2 * half + 1, 2 * half + 1, r, COL_MOUTH);
  } else {                                                // tilted: two triangles with rounded edges
    float px[4], py[4], k = half - r;
    const int sx[] = { -1, 1, 1, -1 }, sy[] = { -1, -1, 1, 1 };
    for (int i = 0; i < 4; i++) {
      px[i] = x + (sx[i] * c - sy[i] * s) * k;
      py[i] = y + (sx[i] * s + sy[i] * c) * k;
    }
    face.fillTriangle(px[0], py[0], px[1], py[1], px[2], py[2], COL_MOUTH);
    face.fillTriangle(px[0], py[0], px[2], py[2], px[3], py[3], COL_MOUTH);
    face.drawWideLine(px[0], py[0], px[2], py[2], 2, COL_MOUTH);   // hides the seam
    for (int i = 0; i < 4; i++) {
      int j = (i + 1) % 4;
      face.drawWideLine(px[i], py[i], px[j], py[j], r, COL_MOUTH);
    }
  }

  // Dots
  auto dot = [&](float dx, float dy, float dr, uint16_t col) {
    face.fillSmoothCircle(x + dx * c - dy * s, y + dx * s + dy * c, dr, col);
  };
  const float d = 11;
  if (value == 1) { dot(0, 0, 6, COL_HEART); return; }
  if (value % 2)  dot(0, 0, 3.8f, COL_BG);
  dot(d, -d, 3.8f, COL_BG);
  dot(-d, d, 3.8f, COL_BG);
  if (value >= 4) { dot(-d, -d, 3.8f, COL_BG); dot(d, d, 3.8f, COL_BG); }
  if (value == 6) { dot(-d, 0, 3.8f, COL_BG);  dot(d, 0, 3.8f, COL_BG); }
}

void drawGameCard(unsigned long now, float open, float bob) {
  bool rolling = gameRolling(now);
  unsigned long gone = min(now - gameStartedAt, GAME_ROLL_MS);
  float p = (float)gone / GAME_ROLL_MS;                   // 0 -> 1 during the roll
  float x = FACE_CX, y = 71;

  if (gameDice) {
    y -= fabsf(sinf(p * PI * 3)) * 26 * (1 - p);          // three smaller and smaller bounces
    x += sinf(p * PI * 2) * 14 * (1 - p);
  } else {
    y -= sinf(p * PI) * 26;                               // up and down once
  }

  // little face on top, watching
  float hy = 18 + bob * 0.5f;
  if (rolling) {
    float lx = (x - FACE_CX) * 0.15f, ly = (y - 58) * 0.12f;
    for (int ex = 46; ex <= 82; ex += 36) {
      float h = max(3.0f, 20 * open);
      face.fillSmoothRoundRect(ex - 8, (int)(hy - h / 2), 16, (int)h, min(8, (int)h / 2), COL_EYE);
      if (open > 0.6f) face.fillSmoothCircle(ex + lx, hy + 2 + ly, 3.4f, COL_SPARKLE);
    }
  } else {
    drawCurve(46, hy + 3, 8, -7 * open, 2.0f, COL_EYE);   // happy ^ ^
    drawCurve(82, hy + 3, 8, -7 * open, 2.0f, COL_EYE);
  }
  drawBlush(26, hy + 11);
  drawBlush(102, hy + 11);
  drawCurve(64, hy + 9, 4, 2.5f, 1.0f, COL_MOUTH);

  if (gameDice) {
    int left = (GAME_ROLL_MS - gone) / 120;               // counts through the sides, ends on the result
    float q = 1 - p;
    drawDie(x, y, q * q * PI * 5, (gameResult - 1 + left) % 6 + 1);
  } else {
    drawCoin(x, y, 22, p * PI * (gameResult ? 9 : 8));    // odd number of half turns = tails
  }

  // the result
  char text[16];
  if (gameDice) snprintf(text, sizeof(text), rolling ? "Rolling..." : "You got %d!", gameResult);
  else          snprintf(text, sizeof(text), "%s", rolling ? "Flipping..." : gameResult ? "Tails!" : "Heads!");
  face.setTextSize(1);
  face.setTextDatum(lgfx::top_center);
  face.setFont(&fonts::FreeSansBold9pt7b);
  face.setTextColor(rolling ? COL_ZZZ : COL_SUN);
  face.drawString(text, FACE_CX, 97);

  face.setFont(&fonts::Font0);
  face.setTextColor(COL_ZZZ);
  face.drawString("tap: again", 31, 118);
  face.setTextColor(COL_EYE);
  face.drawString(gameDice ? "hold: coin" : "hold: dice", 97, 118);
  face.setTextDatum(lgfx::top_left);
}
