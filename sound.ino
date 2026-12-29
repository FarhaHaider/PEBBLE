// =====================================================
// SOUND — cute chirps through the MAX98357A amp + speaker
//
// Sounds play on the ESP32's second core, so the face never pauses.
// The amp is only switched on while a sound plays (less electrical
// noise near the touch sensor, and no idle hiss).
// Settings (on/off, volume, pins) are at the top of pebble.
// =====================================================

// (the list of sounds, enum SoundId, is at the top of pebble)

const int SOUND_RATE = 22050;
I2SClass i2sOut;
QueueHandle_t soundQueue = NULL;
bool i2sRunning = false;
volatile bool soundAbort = false;   // set by soundStop(): cut the current clip short
float soundVol = SOUND_VOLUME;


// ---------- Tone building blocks ----------

// Tone that glides from f0 to f1 Hz, with tiny fades so there are no clicks
void glide(float f0, float f1, int ms, float vol = 1.0f) {
  const int total = SOUND_RATE * ms / 1000;
  const int fade  = min(total / 4, SOUND_RATE * 8 / 1000);
  int16_t buf[256 * 2];
  float phase = 0;
  int n = 0;
  float amp = 32767.0f * soundVol * vol;

  while (n < total) {
    int chunk = min(256, total - n);
    for (int i = 0; i < chunk; i++, n++) {
      float p = (float)n / total;
      float f = f0 + (f1 - f0) * p;
      float env = 1.0f;
      if (n < fade)         env = (float)n / fade;
      if (total - n < fade) env = (float)(total - n) / fade;
      int16_t s = (int16_t)(sinf(phase) * amp * env);
      buf[i * 2] = s;
      buf[i * 2 + 1] = s;
      phase += 2.0f * PI * f / SOUND_RATE;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
    }
    i2sOut.write((uint8_t *)buf, chunk * 4);
  }
}

void note(float f, int ms, float vol = 1.0f) { glide(f, f, ms, vol); }

void rest(int ms) {
  int16_t buf[256 * 2] = {0};
  int total = SOUND_RATE * ms / 1000;
  while (total > 0) {
    int chunk = min(256, total);
    i2sOut.write((uint8_t *)buf, chunk * 4);
    total -= chunk;
  }
}

// Musical notes (Hz) — "N_" prefix because D5/A5 are also XIAO pin names
const float N_C5 = 523.3f, N_D5 = 587.3f, N_E5 = 659.3f, N_G5 = 784.0f;
const float N_C6 = 1046.5f, N_E6 = 1318.5f, N_G6 = 1568.0f;


// ---------- The sounds ----------

void playSoundNow(int id) {
  switch (id) {
    case SND_BIP:        // soft little "bip" (normal face, intro pages)
      glide(900, 1200, 60, 0.7f);
      break;

    case SND_HAPPY:      // "bwip-bwip!"
      glide(700, 1400, 90); rest(30); glide(900, 1800, 90);
      break;

    case SND_LOVE:       // "mwah~" two sweet high notes
      glide(1000, 1500, 120); rest(40); glide(1500, 1200, 220, 0.8f);
      break;

    case SND_WAKE:       // surprised "whoop!"
      glide(400, 1600, 180);
      break;

    case SND_YAWN:       // sleepy falling "wooo"
      glide(700, 300, 500, 0.6f);
      break;

    case SND_SAD:        // "aww" falling two notes
      glide(700, 600, 200, 0.7f); rest(40); glide(550, 380, 350, 0.7f);
      break;

    case SND_WINK:       // cheeky "bl-ip"
      glide(1200, 800, 60); rest(20); glide(1400, 2000, 70);
      break;

    case SND_GIGGLE:     // bouncy "hehehe"
      for (int i = 0; i < 4; i++) { glide(1300 + i * 80, 950 + i * 80, 65); rest(40); }
      break;

    case SND_WATER:      // water-drop "bloop bloop"
      for (int i = 0; i < 2; i++) { glide(1400, 500, 90); rest(110); }
      glide(1600, 600, 110);
      break;

    case SND_DRANK:      // happy jingle C-E-G-C
      note(N_C5, 100); rest(20); note(N_E5, 100); rest(20); note(N_G5, 100); rest(20); note(N_C6, 220);
      break;

    case SND_QUOTE:      // gentle "ding-ding"
      note(N_E6, 120, 0.6f); rest(60); note(N_C6, 200, 0.6f);
      break;

    case SND_CLOCK:      // "tick-tock"
      note(1800, 30, 0.6f); rest(120); note(1300, 30, 0.6f);
      break;

    case SND_WEATHER:    // three rising notes
      note(N_G5, 80); rest(20); note(N_C6, 80); rest(20); note(N_E6, 140);
      break;

    case SND_MORNING:    // little sunrise tune
      note(N_G5, 140, 0.8f); rest(30); note(N_C6, 140, 0.8f); rest(30);
      note(N_E6, 140, 0.8f); rest(30); note(N_G6, 300, 0.8f);
      break;

    case SND_CONNECTED:  // "ta-da!"
      note(N_C6, 90); rest(30); note(N_G6, 220);
      break;

    case SND_HELLO:      // "hel-lo!"
      glide(800, 1100, 120); rest(60); glide(1000, 1500, 200);
      break;

    case SND_SNOOZE:     // "okay, later" falling two notes
      note(N_G5, 100, 0.6f); rest(30); note(N_D5, 160, 0.6f);
      break;

    case SND_FOCUS:      // "ready, go!" two rising notes
      note(N_G5, 100, 0.7f); rest(40); note(N_C6, 180, 0.7f);
      break;

    case SND_SNEEZE:     // "ah... ahh... choo!"
      glide(600, 750, 250, 0.4f); rest(350); glide(700, 950, 300, 0.5f); rest(350);
      glide(2200, 500, 130, 0.9f);
      break;

    case SND_HUM:        // soft little tune
      note(N_C5, 260, 0.4f); rest(60); note(N_E5, 260, 0.4f); rest(60); note(N_G5, 420, 0.4f); rest(120);
      note(N_E5, 260, 0.4f); rest(60); note(N_G5, 260, 0.4f); rest(60); note(N_C5, 520, 0.4f);
      break;

    case SND_FIREWORK:   // "fweeee... pop!" twice
      for (int i = 0; i < 2; i++) { glide(500, 2200, 450, 0.5f); rest(60); glide(900, 200, 120, 0.9f); rest(150); }
      break;

    case SND_SPOOKY:     // ghostly "wooOOooo"
      glide(350, 700, 500, 0.6f); glide(700, 320, 700, 0.6f);
      break;

    case SND_EID:        // gentle bells
      note(N_E5, 220, 0.6f); rest(50); note(N_G5, 220, 0.6f); rest(50); note(N_C6, 220, 0.6f); rest(50); note(N_E6, 450, 0.6f);
      break;

    case SND_ALARM:      // cheerful wake-up tune
      for (int i = 0; i < 2 && !soundAbort; i++) {
        note(N_G5, 130); rest(30); note(N_C6, 130); rest(30); note(N_E6, 130); rest(30);
        note(N_G6, 260); rest(60); note(N_E6, 130); rest(30); note(N_G6, 300); rest(150);
      }
      break;

    case SND_COIN:       // "ting!", spinning, then it lands
      note(N_G6, 80, 0.7f);
      for (int i = 0; i < 12 && !soundAbort; i++) { glide(1900, 2200, 25, 0.3f); rest(75); }
      rest(60); note(N_E6, 60, 0.7f); rest(40); note(N_E6, 100, 0.5f);
      break;

    case SND_DICE:       // rattle, slower and slower
      for (int i = 0; i < 9 && !soundAbort; i++) { glide(900 - (i % 3) * 150, 400, 30, 0.7f); rest(50 + i * 18); }
      note(N_C5, 90, 0.7f);
      break;

    case SND_BIRTHDAY:
      playBirthdaySong();
      break;

    case SND_CHEER:      // focus timer finished: happy little fanfare
      note(N_C6, 90, 0.8f); rest(30); note(N_C6, 90, 0.8f); rest(30);
      note(N_E6, 120, 0.8f); rest(30); note(N_G6, 260, 0.8f);
      break;
  }
}


// ---------- Voice (clips from src/voice_data.h) ----------
// Queue ids: 0..99 = chirps above, VOICE_ID_BASE + clip = a spoken clip,
// VOICE_PAUSE = a short breath between parts of a sentence.

const int VOICE_ID_BASE = 1000;
const int VOICE_PAUSE   = 900;
int16_t ulawTable[256];

// "Happy Birthday" (a tap stops it)
void playBirthdaySong() {
  const float G = 784.0f, A = 880.0f, B = 987.8f, C = 1046.5f, D = 1174.7f, E = 1318.5f, F = 1396.9f, G2 = 1568.0f;
  const float tune[][2] = {              // note, beats
    { G, 0.75f }, { G, 0.25f }, { A, 1 }, { G, 1 }, { C, 1 }, { B, 2 },
    { G, 0.75f }, { G, 0.25f }, { A, 1 }, { G, 1 }, { D, 1 }, { C, 2 },
    { G, 0.75f }, { G, 0.25f }, { G2, 1 }, { E, 1 }, { C, 1 }, { B, 1 }, { A, 1.5f },
    { F, 0.75f }, { F, 0.25f }, { E, 1 }, { C, 1 }, { D, 1 }, { C, 2 },
  };
  for (auto &n : tune) {
    if (soundAbort) return;
    note(n[0], n[1] * 320 - 30, 0.6f);
    rest(30);
  }
}

void buildUlawTable() {
  for (int i = 0; i < 256; i++) {
    int u = ~i & 0xFF;
    int sign = u & 0x80, exp = (u >> 4) & 7, mant = u & 0x0F;
    int s = (((mant << 3) + 0x84) << exp) - 0x84;
    ulawTable[i] = sign ? -s : s;
  }
}

// Plays one clip. Stored at 11025 Hz; doubled to 22050 Hz with smoothing.
void playVoiceClip(int clip) {
  if (clip < 0 || clip >= V_COUNT) return;
  const uint8_t *d = VOICE_DATA + VOICE_CLIPS[clip].offset;
  uint32_t len = VOICE_CLIPS[clip].length;
  float vol = min(1.0f, soundVol * VOICE_BOOST);
  int16_t buf[256 * 2];
  int n = 0;
  float prev = 0;

  for (uint32_t i = 0; i < len && !soundAbort; i++) {
    float cur = ulawTable[d[i]] * vol;
    int16_t mid = (int16_t)((prev + cur) * 0.5f);   // in-between sample
    int16_t s   = (int16_t)cur;
    buf[n++] = mid; buf[n++] = mid;
    buf[n++] = s;   buf[n++] = s;
    prev = cur;
    if (n >= 256 * 2) { i2sOut.write((uint8_t *)buf, n * 2); n = 0; }
  }
  if (n) i2sOut.write((uint8_t *)buf, n * 2);
  if (!soundAbort) rest(VOICE_WORD_GAP_MS);   // tiny breath between words, so sentences aren't rushed
}

// Quieter during quiet hours. The alarm has its own volume.
float soundLevel() {
  if (alarmRinging()) return alarmVolume();
  return cfgVolume * (isQuietHours() && !alarmGreeting() ? 0.4f : 1.0f);
}

void playQueued(int id) {
  soundVol = soundLevel();
  if (id >= VOICE_ID_BASE) {
    if (cfgVoice) playVoiceClip(id - VOICE_ID_BASE);
  } else if (id == VOICE_PAUSE) {
    rest(250);
  } else {
    playSoundNow(id);
  }
}


// ---------- Background player ----------

void soundTask(void *arg) {
  int id;
  while (true) {
    xQueueReceive(soundQueue, &id, portMAX_DELAY);    // wait for a sound

    if (!i2sRunning) {
      i2sOut.setPins(SPK_BCLK, SPK_LRC, SPK_DIN);
      if (!i2sOut.begin(I2S_MODE_STD, SOUND_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
        Serial.println("Sound: I2S failed to start");
        continue;
      }
      i2sRunning = true;
      rest(20);
    }

    soundAbort = false;
    playQueued(id);

    // More sounds queued? play them; otherwise switch the amp off
    while (xQueueReceive(soundQueue, &id, pdMS_TO_TICKS(400)) == pdTRUE) {
      soundAbort = false;
      playQueued(id);
    }
    rest(50);
    i2sOut.end();
    i2sRunning = false;
  }
}

// ---------- Called from the main sketch ----------

void soundSetup() {
  if (!SOUND_ENABLED) return;
  buildUlawTable();
  soundQueue = xQueueCreate(24, sizeof(int));   // room for a whole sentence
  xTaskCreatePinnedToCore(soundTask, "sound", 4096, NULL, 2, NULL, 0);
}

void playSound(int id) {
  if (!SOUND_ENABLED || !soundQueue || id < 0) return;
  xQueueSend(soundQueue, &id, 0);     // never waits; drops the sound if the queue is full
}

// Stop talking: cut the current clip and forget anything queued
void soundStop() {
  if (!soundQueue) return;
  xQueueReset(soundQueue);
  soundAbort = true;
}


// ---------- Speaking sentences ----------

void sayClip(int clip) { playSound(VOICE_ID_BASE + clip); }
void sayPause()        { playSound(VOICE_PAUSE); }

// -12, 7, 45, 103 ...
void sayNumber(int n) {
  if (n < 0)   { sayClip(V_MINUS); n = -n; }
  if (n >= 100) { sayClip(V_HUNDRED); n -= 100; if (n == 0) return; }
  if (n < 20)  { sayClip(V_NUM_0 + n); return; }
  sayClip(V_TENS_20 + (n / 10 - 2));
  if (n % 10)  sayClip(V_NUM_0 + n % 10);
}

// "It's three forty five P M"
void sayTime() {
  struct tm t;
  if (!nowTm(t)) return;
  int h = t.tm_hour % 12;
  if (h == 0) h = 12;
  sayClip(V_ITS);
  if (CLOCK_12H) sayNumber(h); else sayNumber(t.tm_hour);
  if (t.tm_min == 0)      sayClip(V_OCLOCK);
  else if (t.tm_min < 10) { sayClip(V_OH); sayNumber(t.tm_min); }
  else                    sayNumber(t.tm_min);
  if (CLOCK_12H) sayClip(t.tm_hour < 12 ? V_AM : V_PM);
}

// "It's twelve degrees and sunny. Feels like nine."
void sayWeather(bool withFeels) {
  if (!weatherValid()) return;
  sayClip(V_ITS);
  sayNumber(weatherTempRounded());
  sayClip(V_DEGREES);
  sayClip(V_AND);
  sayClip(weatherLabelClip());
  if (withFeels) {
    sayPause();
    sayClip(V_FEELS_LIKE);
    sayNumber(weatherFeelsRounded());
  }
}

// "Yay! That's cup number three"
void sayCups(int n) {
  sayClip(V_CUP_NUMBER);
  sayNumber(n);
}

void sayQuote(int i) {
  if (i >= 0 && i < VOICE_NUM_QUOTES) sayClip(V_QUOTE_0 + i);
}

void sayIntroPage(int page) {
  const int clips[] = { V_HELLO, V_INTRO_TAP, V_INTRO_HOLD, V_INTRO_WATER, V_INTRO_FRIENDS };
  if (page >= 0 && page < 5) sayClip(clips[page]);
}

// What Pebble says along with each reaction (used by react())
void speakReaction(int e) {
  switch (e) {
    case DRANK:     sayCups(cupsToday); break;
    case QUOTE:     sayQuote(currentQuote); break;
    case CLOCK:     sayTime(); break;
    case WEATHER:   sayWeather(true); break;
    case CONNECTED: sayClip(V_ONLINE); break;
    case CHEER:     sayClip(focusCheerClip()); break;
    case HOLIDAY:   sayClip(holidayClip()); break;
    case GAME:      sayClip(gameClip()); break;
    case MORNING:
      sayClip(V_GOOD_MORNING);
      if (weatherValid()) { sayPause(); sayWeather(false); }
      break;
  }
}

// Sound for each mood you tap through
int moodSound(int m) {
  switch (m) {
    case HAPPY:     return SND_HAPPY;
    case LOVE:      return SND_LOVE;
    case SURPRISED: return SND_WAKE;
    case SLEEPY:    return SND_YAWN;
    case SAD:       return SND_SAD;
    case WINK:      return SND_WINK;
    default:        return SND_BIP;
  }
}

// Sound for each reaction (used by react())
int reactionSound(int e) {
  switch (e) {
    case GIGGLE:    return SND_GIGGLE;
    case SURPRISED: return SND_WAKE;
    case DRANK:     return SND_DRANK;
    case QUOTE:     return SND_QUOTE;
    case CLOCK:     return SND_CLOCK;
    case WEATHER:   return SND_WEATHER;
    case MORNING:   return SND_MORNING;
    case CONNECTED: return SND_CONNECTED;
    case CHEER:     return SND_CHEER;
    case HOLIDAY:   return holidaySound();
    case SNOOZED:   return SND_SNOOZE;
    case GAME:      return gameSound();
    default:        return -1;
  }
}
