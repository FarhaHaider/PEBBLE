// =====================================================
// SETTINGS PAGE — change Pebble's settings from your phone
//
// Hold Pebble for 3 seconds: WiFi comes on and the screen shows a QR code.
// Scan it with a phone on the same WiFi to open the page. It closes when you
// tap Done, or after 5 minutes without use, and WiFi goes off again.
//
// Only settings that differ from the code are stored, so changing a value at
// the top of pebble still works for everything you haven't set on the phone.
// =====================================================

const unsigned long SETTINGS_IDLE_MS = 5UL * 60 * 1000;   // close after 5 min without use
const int QUOTE_MAX_CHARS = 45;                            // what fits on the little screen

bool settingsOn    = false;     // QR screen showing (or still connecting)
bool settingsReady = false;     // the page can be opened
unsigned long settingsUsedAt  = 0;
unsigned long settingsCloseAt = 0;    // close shortly after the phone gets its reply
bool settingsForget = false;          // "Forget WiFi" was tapped


bool settingsActive() { return settingsOn; }


// ---------- Loading and saving ----------

// Stores a number only if it differs from the value in the code
void keepInt(const char *key, int value, int standard) {
  if (value != standard)       prefs.putInt(key, value);
  else if (prefs.isKey(key))   prefs.remove(key);
}

void settingsLoad() {
  cfgVolume     = prefs.getInt("volume",   (int)lroundf(SOUND_VOLUME * 100)) / 100.0f;
  cfgVoice      = prefs.getInt("voice",    VOICE_ENABLED);
  cfgIdleSounds = prefs.getInt("idleSnd",  IDLE_SOUNDS);
  cfgWaterMin   = prefs.getInt("waterMin", WATER_EVERY_MIN);
  cfgQuoteMin   = prefs.getInt("quoteMin", QUOTE_EVERY_MIN);
  cfgFocusMin   = prefs.getInt("focusMin", FOCUS_MIN);
  cfgBreakMin   = prefs.getInt("breakMin", BREAK_MIN);
  cfgQuietStart = prefs.getInt("quietA",   QUIET_START_HOUR);
  cfgQuietEnd   = prefs.getInt("quietB",   QUIET_END_HOUR);
  cfgBdayMonth  = prefs.getInt("bdayM",    BIRTHDAY_MONTH);
  cfgBdayDay    = prefs.getInt("bdayD",    BIRTHDAY_DAY);
  cfgHolidays   = prefs.getInt("holidays", HOLIDAY_LOOKS);
  cfgDemo       = prefs.getInt("demo",     DEMO_MODE);
  cfgAlarmOn     = prefs.getInt("alarmOn",   ALARM_ON);
  cfgAlarmTime   = prefs.getInt("alarmTime", ALARM_HOUR * 60 + ALARM_MINUTE);
  cfgAlarmDays   = prefs.getInt("alarmDays", ALARM_DAYS);
  cfgAlarmVolume = prefs.getInt("alarmVol",  (int)lroundf(ALARM_VOLUME * 100)) / 100.0f;
  myQuotesLoad(prefs.getString("quotes", ""));
}

void settingsStore() {
  keepInt("volume",   lroundf(cfgVolume * 100), lroundf(SOUND_VOLUME * 100));
  keepInt("voice",    cfgVoice,      VOICE_ENABLED);
  keepInt("idleSnd",  cfgIdleSounds, IDLE_SOUNDS);
  keepInt("waterMin", cfgWaterMin,   WATER_EVERY_MIN);
  keepInt("quoteMin", cfgQuoteMin,   QUOTE_EVERY_MIN);
  keepInt("focusMin", cfgFocusMin,   FOCUS_MIN);
  keepInt("breakMin", cfgBreakMin,   BREAK_MIN);
  keepInt("quietA",   cfgQuietStart, QUIET_START_HOUR);
  keepInt("quietB",   cfgQuietEnd,   QUIET_END_HOUR);
  keepInt("bdayM",    cfgBdayMonth,  BIRTHDAY_MONTH);
  keepInt("bdayD",    cfgBdayDay,    BIRTHDAY_DAY);
  keepInt("holidays", cfgHolidays,   HOLIDAY_LOOKS);
  keepInt("demo",     cfgDemo,       DEMO_MODE);
  keepInt("alarmOn",   cfgAlarmOn,   ALARM_ON);
  keepInt("alarmTime", cfgAlarmTime, ALARM_HOUR * 60 + ALARM_MINUTE);
  keepInt("alarmDays", cfgAlarmDays, ALARM_DAYS);
  keepInt("alarmVol",  lroundf(cfgAlarmVolume * 100), lroundf(ALARM_VOLUME * 100));
  prefs.putString("quotes", myQuotesText());
}


// ---------- Your own quotes ----------

// Phones type curly quotes, long dashes and emoji; the screen font only has plain letters
String plainText(const String &s) {
  String out;
  for (unsigned int i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (c == '\t') c = ' ';
    if (c >= 32 && c < 127) { out += (char)c; continue; }
    if (c == 0xE2 && i + 2 < s.length() && (uint8_t)s[i + 1] == 0x80) {
      uint8_t d = s[i + 2];
      if (d == 0x98 || d == 0x99) out += '\'';
      if (d == 0x9C || d == 0x9D) out += '"';
      if (d == 0x93 || d == 0x94) out += '-';
      if (d == 0xA6)              out += "...";
      i += 2;
    }
  }
  out.trim();
  return out;
}

// One quote per line
void myQuotesLoad(const String &text) {
  numMyQuotes = 0;
  String line;
  for (unsigned int i = 0; i <= text.length() && numMyQuotes < MAX_MY_QUOTES; i++) {
    char c = i < text.length() ? text[i] : '\n';
    if (c == '\r') continue;
    if (c != '\n') { line += c; continue; }
    line = plainText(line);
    if (line.length() > (unsigned int)QUOTE_MAX_CHARS) line = line.substring(0, QUOTE_MAX_CHARS);
    if (line.length()) myQuotes[numMyQuotes++] = line;
    line = "";
  }
}

String myQuotesText() {
  String out;
  for (int i = 0; i < numMyQuotes; i++) {
    if (i) out += '\n';
    out += myQuotes[i];
  }
  return out;
}


// ---------- The page ----------

String numberField(const char *label, const char *name, int value, int low, int high, const char *unit) {
  return String("<label>") + label + "<span><input type='number' name='" + name + "' value='" + String(value) +
         "' min='" + String(low) + "' max='" + String(high) + "' required> " + unit + "</span></label>";
}

String switchField(const char *label, const char *name, bool on) {
  return String("<label>") + label + "<input type='checkbox' name='" + name + "' value='1'" + (on ? " checked" : "") + "></label>";
}

String volumeField(const char *label, const char *name, float value, int low) {
  String v = String((int)lroundf(value * 100));
  return String("<label>") + label + " <span><output>" + v + "</output>%</span><input type='range' name='" + name +
         "' min='" + String(low) + "' max='100' step='5' value='" + v +
         "' oninput=\"this.parentNode.querySelector('output').value=this.value\"></label>";
}

String hourField(const char *label, const char *name, int value) {
  String s = String("<label>") + label + "<select name='" + name + "'>";
  for (int h = 0; h < 24; h++) {
    int h12 = h % 12 == 0 ? 12 : h % 12;
    s += String("<option value='") + String(h) + "'" + (h == value ? " selected" : "") + ">" +
         String(h12) + (h < 12 ? " am" : " pm") + "</option>";
  }
  return s + "</select></label>";
}

void settingsPage() {
  settingsUsedAt = millis();
  String h = FPSTR(PAGE_HEAD);
  h.reserve(9000);
  h += FPSTR(SETTINGS_STYLE);
  h += "<h1>Pebble's settings</h1><form id='f'>";

  char at[24];
  snprintf(at, sizeof(at), "%02d:%02d", cfgAlarmTime / 60, cfgAlarmTime % 60);
  h += "<h2>Alarm</h2>";
  h += switchField("Alarm on", "alarmOn", cfgAlarmOn);
  h += String("<label>Wake me at<input type='time' name='alarmTime' value='") + at + "' required></label>";
  h += "<label>Days<select name='alarmDays'>";
  const char *days[] = { "Every day", "Monday to Friday", "Weekends" };
  for (int i = 0; i < 3; i++) {
    h += String("<option value='") + String(i) + "'" + (i == cfgAlarmDays ? " selected" : "") + ">" + days[i] + "</option>";
  }
  h += "</select></label>";
  h += volumeField("Alarm volume", "alarmVol", cfgAlarmVolume, 10);
  h += "<p><small>Tap Pebble to snooze for " + String(ALARM_SNOOZE_MIN) + " minutes, hold it to stop. It rings during quiet hours too.</small></p>";

  h += "<h2>Sound</h2>";
  h += volumeField("Volume", "volume", cfgVolume, 0);
  h += switchField("Talking", "voice", cfgVoice);
  h += switchField("Sounds when idle (sneeze, hum)", "idleSnd", cfgIdleSounds);

  h += "<h2>Reminders</h2>";
  h += numberField("Drink water every", "waterMin", cfgWaterMin, 5, 480, "min");
  h += numberField("Show a quote every", "quoteMin", cfgQuoteMin, 5, 480, "min");

  h += "<h2>Focus timer</h2>";
  h += numberField("Focus for", "focusMin", cfgFocusMin, 1, 180, "min");
  h += numberField("Break for", "breakMin", cfgBreakMin, 1, 60, "min");

  h += "<h2>Quiet hours</h2>";
  h += hourField("From", "quietA", cfgQuietStart);
  h += hourField("Until", "quietB", cfgQuietEnd);
  h += "<p><small>No reminders or quotes, and quieter sounds. Pick the same hour twice to turn this off.</small></p>";

  h += "<h2>Special days</h2><label>Your birthday<span><select name='bdayM'>";
  for (int i = 0; i <= 12; i++) {
    h += String("<option value='") + String(i) + "'" + (i == cfgBdayMonth ? " selected" : "") + ">" +
         (i ? MONTH_NAMES[i - 1] : "Not set") + "</option>";
  }
  h += "</select> <input type='number' name='bdayD' min='1' max='31' value='" + String(max(1, cfgBdayDay)) + "' required></span></label>";
  h += switchField("Holiday looks", "holidays", cfgHolidays);

  h += "<h2>Your own quotes</h2><textarea name='quotes' placeholder='One quote per line'>";
  h += htmlEscape(myQuotesText());
  h += "</textarea><p><small>Up to 20, one per line, 45 characters each. Pebble shows these but can't say them out loud.</small></p>";

  h += "<h2>Testing</h2>";
  h += switchField("Demo mode (everything happens fast)", "demo", cfgDemo);

  h += "<p id='msg'></p><button class='go' type='submit'>Save</button></form>"
       "<div id='more'><button class='alt' onclick='done()'>Done, close settings</button>"
       "<button class='alt' onclick='reset()'>Back to standard settings</button>"
       "<button class='alt bad' onclick='forget()'>Forget WiFi</button></div>";
  h += FPSTR(SETTINGS_SCRIPT);
  h += FPSTR(PAGE_TAIL);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html", h);
}


// ---------- Buttons on the page ----------

// These only work while the settings screen is open
bool settingsAllowed() {
  settingsUsedAt = millis();
  if (settingsOn) return true;
  server.send(403, "text/plain", "Settings are closed. Hold Pebble for 3 seconds to open them.");
  return false;
}

int argInt(const char *name, int low, int high, int now) {
  if (!server.hasArg(name) || server.arg(name).length() == 0) return now;
  return constrain((int)server.arg(name).toInt(), low, high);
}

// New times count from now
void settingsApplied() {
  unsigned long now = millis();
  nextWaterAt = now + waterEvery();
  nextQuoteAt = now + quoteEvery();
}

void handleSettingsSave() {
  if (!settingsAllowed()) return;
  if (!server.hasArg("volume")) { server.send(400, "text/plain", "Nothing to save"); return; }
  cfgVolume     = argInt("volume", 0, 100, lroundf(cfgVolume * 100)) / 100.0f;
  cfgVoice      = server.hasArg("voice");        // unticked boxes aren't sent
  cfgIdleSounds = server.hasArg("idleSnd");
  cfgWaterMin   = argInt("waterMin", 5, 480, cfgWaterMin);
  cfgQuoteMin   = argInt("quoteMin", 5, 480, cfgQuoteMin);
  cfgFocusMin   = argInt("focusMin", 1, 180, cfgFocusMin);
  cfgBreakMin   = argInt("breakMin", 1, 60, cfgBreakMin);
  cfgQuietStart = argInt("quietA", 0, 23, cfgQuietStart);
  cfgQuietEnd   = argInt("quietB", 0, 23, cfgQuietEnd);
  cfgBdayMonth  = argInt("bdayM", 0, 12, cfgBdayMonth);
  cfgBdayDay    = argInt("bdayD", 1, 31, cfgBdayDay);
  cfgHolidays   = server.hasArg("holidays");
  cfgDemo       = server.hasArg("demo");
  cfgAlarmOn     = server.hasArg("alarmOn");
  cfgAlarmDays   = argInt("alarmDays", 0, 2, cfgAlarmDays);
  cfgAlarmVolume = argInt("alarmVol", 10, 100, lroundf(cfgAlarmVolume * 100)) / 100.0f;
  int hh, mm;
  if (sscanf(server.arg("alarmTime").c_str(), "%d:%d", &hh, &mm) == 2 && hh >= 0 && hh < 24 && mm >= 0 && mm < 60) {
    cfgAlarmTime = hh * 60 + mm;
  }
  if (server.hasArg("quotes")) myQuotesLoad(server.arg("quotes"));
  settingsStore();
  settingsApplied();
  server.send(200, "text/plain", "ok");
  playSound(SND_HAPPY);                          // so you can hear the new volume
  Serial.printf("Settings saved (%d own quotes)\n", numMyQuotes);
}

void handleSettingsReset() {
  if (!settingsAllowed()) return;
  const char *keys[] = { "volume", "voice", "idleSnd", "waterMin", "quoteMin", "focusMin", "breakMin",
                         "quietA", "quietB", "bdayM", "bdayD", "holidays", "demo",
                         "alarmOn", "alarmTime", "alarmDays", "alarmVol" };
  for (const char *k : keys) if (prefs.isKey(k)) prefs.remove(k);
  settingsLoad();
  settingsApplied();
  server.send(200, "text/plain", "ok");
  Serial.println("Settings back to standard");
}

void handleSettingsDone() {
  if (!settingsAllowed()) return;
  server.send(200, "text/plain", "ok");
  settingsCloseAt = millis() + 1000;
}

void handleSettingsForget() {
  if (!settingsAllowed()) return;
  server.send(200, "text/plain", "ok");
  settingsForget = true;
  settingsCloseAt = millis() + 1000;
}


// ---------- Called from the main sketch ----------

// Held for 3 seconds
void settingsOpen(unsigned long now) {
  if (settingsOn || !WIFI_ENABLED) return;
  soundStop();
  if (!wifiForSettings(now)) return;     // no WiFi yet: the Pebble-Setup screen opened instead
  settingsOn = true;
  settingsReady = false;
  settingsForget = false;
  settingsCloseAt = 0;
  settingsUsedAt = now;
  Serial.println("Opening settings...");
}

void settingsClose(unsigned long now) {
  if (!settingsOn) return;
  if (settingsReady) server.stop();
  settingsOn = settingsReady = false;
  settingsCloseAt = 0;
  lastInteraction = now;
  Serial.println("Settings closed");     // the WiFi tab now switches the radio off
}

void settingsLoop(unsigned long now) {
  if (!settingsOn) return;
  if (!settingsReady && wifiConnected) {
    settingsReady = true;
    settingsUsedAt = now;
    wifiAddRoutes();
    server.begin();
    Serial.printf("Settings page: http://%s\n", WiFi.localIP().toString().c_str());
  }
  if (settingsReady) server.handleClient();

  now = millis();                        // a request may just have changed the times
  bool finished = settingsCloseAt && now >= settingsCloseAt;
  if (finished || now - settingsUsedAt > SETTINGS_IDLE_MS) {
    settingsClose(now);
    if (settingsForget) wifiForget();
    settingsForget = false;
  }
}

void drawSettingsScreen(unsigned long now, float open) {
  face.fillScreen(COL_BG);
  if (settingsReady) {
    String ip = WiFi.localIP().toString();
    drawQrCode(("HTTP://" + ip + "/").c_str());    // capitals make a smaller, clearer code
    face.setFont(&fonts::Font0);
    face.setTextSize(1);
    face.setTextDatum(lgfx::top_center);
    face.setTextColor(COL_MOUTH);
    face.drawString(ip, FACE_CX, 115);
    face.setTextDatum(lgfx::top_left);
  } else {
    float ey = 34 + sinf(now / 500.0f) * 1.5f;
    drawEye(46, ey, 18, 26, open);
    drawEye(82, ey, 18, 26, open);
    drawWrapped("Opening settings...", 60, 120, COL_MOUTH);
  }
  face.pushSprite(0, 0);
}

// QR code at the top of the screen, with the white edge phones need.
// (Reads the dots directly: the library's own getModule() isn't reliable from C++.)
void drawQrCode(const char *text) {
  QRCode qr;
  uint8_t dots[56];                                  // 21 x 21 dots
  if (lgfx_qrcode_initText(&qr, dots, 1, ECC_LOW, text) != 0) return;
  face.fillRect(6, 0, 116, 108, COL_SPARKLE);
  for (int y = 0; y < qr.size; y++) {
    for (int x = 0; x < qr.size; x++) {
      int i = y * qr.size + x;
      if (dots[i >> 3] >> (7 - (i & 7)) & 1) face.fillRect(22 + x * 4, 12 + y * 4, 4, 4, COL_BG);
    }
  }
}
