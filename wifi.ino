// =====================================================
// WIFI SETUP — "Pebble-Setup" hotspot
//
// No WiFi saved yet?  Pebble opens a hotspot called "Pebble-Setup".
// Join it on your phone (the password is on Pebble's screen), a setup page pops up, pick your WiFi and
// type the password. Pebble saves it and connects.
//
// To change the WiFi later: hold Pebble for 3 seconds and use "Forget WiFi" on the
// settings page. If the saved WiFi can't be reached, the hotspot opens instead.
// Note: the ESP32 only works with 2.4 GHz WiFi (not 5 GHz).
// =====================================================

const char *SETUP_AP_NAME = "Pebble-Setup";

// Lower radio power = less interference with the touch sensor and smaller
// power spikes. Plenty for a desk near the router; raise it if WiFi is flaky.
const wifi_power_t WIFI_TX_POWER = WIFI_POWER_11dBm;
const unsigned long CONNECT_TIMEOUT_MS = 20000;

WebServer server(80);
DNSServer dns;

enum SetupPhase { PHASE_WAITING, PHASE_PHONE_JOINED, PHASE_CONNECTING, PHASE_FAILED };

bool portalActive   = false;
bool routesAdded    = false;
bool setupScreen    = false;   // full-screen setup instructions showing
int  setupPhase     = PHASE_WAITING;

bool wifiConnected  = false;
bool connecting     = false;
bool connectFromPortal = false;
unsigned long connectStartedAt = 0;
unsigned long applyCredsAt = 0;     // connect shortly after the phone gets its reply
unsigned long stopPortalAt = 0;
unsigned long portalStartedAt = 0;
const unsigned long PORTAL_IDLE_MS = 5UL * 60 * 1000;   // give up and use the saved WiFi again
String pendingSsid, pendingPass;
String setupPass;                   // password of the setup hotspot, shown on the screen


// ---------- Web page ----------

String htmlEscape(const String &s) {
  String out;
  for (unsigned int i = 0; i < s.length(); i++) {
    char c = s[i];
    if      (c == '&')  out += "&amp;";
    else if (c == '<')  out += "&lt;";
    else if (c == '>')  out += "&gt;";
    else if (c == '"')  out += "&quot;";
    else if (c == '\'') out += "&#39;";
    else out += c;
  }
  return out;
}

const char PAGE_HEAD[] PROGMEM = R"HTML(<!doctype html><html><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Pebble Setup</title>
<style>
body{font-family:-apple-system,system-ui,sans-serif;background:#0a0c18;color:#eef;margin:0;padding:24px;}
.card{max-width:380px;margin:auto;}
h1{font-size:26px;margin:0 0 4px;color:#78cdff;}
p{color:#aab;line-height:1.4}
.net{display:block;width:100%;text-align:left;padding:12px 14px;margin:6px 0;border-radius:12px;
 border:1px solid #2a3050;background:#151a30;color:#eef;font-size:16px;}
.net small{float:right;color:#78cdff}
input{width:100%;box-sizing:border-box;padding:12px 14px;margin:6px 0 12px;border-radius:12px;
 border:1px solid #2a3050;background:#151a30;color:#fff;font-size:16px;}
button.go{width:100%;padding:14px;border:0;border-radius:12px;background:#78cdff;color:#0a0c18;
 font-size:17px;font-weight:700;}
a{color:#78cdff}
.eyes{font-size:34px;letter-spacing:6px}
</style></head><body><div class="card">
<div class="eyes">&#9673; &#9673;</div>
)HTML";

const char PAGE_TAIL[] PROGMEM = "</div></body></html>";

void handleRoot() {
  if (settingsActive()) { settingsPage(); return; }
  String html = FPSTR(PAGE_HEAD);
  html += "<h1>Hi, I'm Pebble!</h1><p>Pick your home WiFi so I can learn the time and weather.</p>";

  int n = WiFi.scanComplete();
  if (n > 0) {
    html += "<p><b>Nearby WiFi</b></p>";
    int shown = 0;
    for (int i = 0; i < n && shown < 15; i++) {
      String ssid = WiFi.SSID(i);
      if (ssid.length() == 0) continue;
      bool dup = false;
      for (int j = 0; j < i; j++) if (WiFi.SSID(j) == ssid) { dup = true; break; }
      if (dup) continue;
      int rssi = WiFi.RSSI(i);
      const char *bars = rssi > -60 ? "&#9679;&#9679;&#9679;" : rssi > -75 ? "&#9679;&#9679;" : "&#9679;";
      String e = htmlEscape(ssid);
      html += "<button class='net' type='button' data-ssid=\"" + e + "\" "
              "onclick=\"document.getElementById('s').value=this.dataset.ssid;"
              "document.getElementById('p').focus()\">" + e + "<small>" + bars + "</small></button>";
      shown++;
    }
    WiFi.scanDelete();
  } else {
    html += "<p>Looking for WiFi networks... <a href='/'>refresh</a></p>";
  }
  if (WiFi.scanComplete() == WIFI_SCAN_FAILED) WiFi.scanNetworks(true);   // refresh for next time

  html += "<form method='POST' action='/save'>"
          "<p><b>WiFi name</b></p><input id='s' name='ssid' maxlength='32' required>"
          "<p><b>Password</b></p><input id='p' name='pass' type='password' maxlength='63'>"
          "<button class='go' type='submit'>Connect Pebble</button></form>"
          "<p><small>Pebble only works with 2.4&nbsp;GHz WiFi. <a href='/'>Refresh list</a></small></p>";
  html += FPSTR(PAGE_TAIL);
  server.send(200, "text/html", html);
}

void handleSave() {
  if (!portalActive) { server.send(403, "text/plain", "WiFi setup is closed"); return; }
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  ssid.trim();

  if (ssid.length() == 0 || ssid.length() > 32 || pass.length() > 63) {
    server.send(400, "text/html", "Hmm, that doesn't look right. <a href='/'>Try again</a>");
    return;
  }

  pendingSsid = ssid;
  pendingPass = pass;
  applyCredsAt = millis() + 1500;
  setupPhase = PHASE_CONNECTING;
  setupScreen = true;

  String html = FPSTR(PAGE_HEAD);
  html += "<h1>Thank you!</h1><p>Pebble is connecting to <b>" + htmlEscape(ssid) +
          "</b>.</p><p>Watch Pebble's screen. If it says the password was wrong, "
          "join <b>Pebble-Setup</b> again and retry.</p>";
  html += FPSTR(PAGE_TAIL);
  server.send(200, "text/html", html);
  Serial.printf("Got WiFi details for \"%s\"\n", ssid.c_str());
}

// Any other address (phones probe these to detect a hotspot) -> setup page
void handleRedirect() {
  if (!portalActive) { server.send(404, "text/plain", "Not found"); return; }
  server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}


// ---------- Hotspot on / off ----------

// 8 random digits, made once and then kept, so your phone can rejoin by itself
String setupPassword() {
  String p = prefs.getString("apPass", "");
  if (p.length() != 8) {
    p = String((int)(10000000 + esp_random() % 90000000));
    prefs.putString("apPass", p);
  }
  return p;
}

// Pages for both the setup hotspot and the settings page
void wifiAddRoutes() {
  if (routesAdded) return;
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/settings", HTTP_POST, handleSettingsSave);
  server.on("/reset", HTTP_POST, handleSettingsReset);
  server.on("/done", HTTP_POST, handleSettingsDone);
  server.on("/forget", HTTP_POST, handleSettingsForget);
  server.onNotFound(handleRedirect);
  routesAdded = true;
}

void startPortal() {
  if (portalActive) return;
  portalStartedAt = millis();
  WiFi.mode(WIFI_AP_STA);
  setupPass = setupPassword();
  if (!WiFi.softAP(SETUP_AP_NAME, setupPass.c_str())) Serial.println("Setup hotspot failed to start");
  WiFi.setTxPower(WIFI_TX_POWER);
  delay(100);
  dns.start(53, "*", WiFi.softAPIP());

  wifiAddRoutes();
  server.begin();
  WiFi.scanNetworks(true);   // scan in the background for the network list
  portalActive = true;
  Serial.printf("Setup hotspot \"%s\" is on — open http://%s\n",
                SETUP_AP_NAME, WiFi.softAPIP().toString().c_str());
}

void stopPortal() {
  if (!portalActive) return;
  server.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  portalActive = false;
  Serial.println("Setup hotspot off");
}


// ---------- Short WiFi "sessions" (WIFI_SAVE_MODE) ----------
// The WiFi radio disturbs the touch sensor, so Pebble only switches it on
// when it needs the internet (sync the clock / get the weather), then off again.

bool sessionActive = false;
bool sessNeedTime = false;       // this session should sync the clock
bool sessNeedWeather = false;    // this session should fetch the weather
bool weatherStarted = false;
unsigned long sessionStartedAt = 0;
unsigned long nextTimeSyncAt = 0;
unsigned long nextWeatherAt  = 0;
const unsigned long SESSION_MAX_MS   = 45000;              // give up after this
const unsigned long SESSION_RETRY_MS = 15UL * 60 * 1000;   // clock: try again 15 min later
const unsigned long WEATHER_RETRY_MS = 10UL * 60 * 1000;   // weather: try again 10 min later

void radioOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiConnected = false;
  connecting = false;
  sessionActive = false;
}

bool startSession(unsigned long now, bool needTime, bool needWeather) {
  String ssid = prefs.getString("ssid", "");
  String pass = prefs.getString("pass", "");
  if (ssid.length() == 0) return false;

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), pass.c_str());
  WiFi.setTxPower(WIFI_TX_POWER);
  connecting = true;
  connectFromPortal = false;
  connectStartedAt = now;
  sessionActive = true;
  sessionStartedAt = now;
  sessNeedTime = needTime;
  sessNeedWeather = needWeather;
  weatherStarted = false;
  if (needTime) clockRequestSync();
  if (needWeather) weatherResetFetch();
  Serial.printf("WiFi on (%s%s): connecting to \"%s\"...\n",
                needTime ? "clock " : "", needWeather ? "weather" : "", ssid.c_str());
  return true;
}


// ---------- Called from the main sketch ----------

void wifiSetup(unsigned long now) {
  WiFi.persistent(false);       // we store the details ourselves
  WiFi.setAutoReconnect(true);

  if (!startSession(now, true, true)) {     // nothing saved yet -> setup hotspot
    startPortal();
    setupScreen = true;
    setupPhase = PHASE_WAITING;
  }
}

void wifiLoop(unsigned long now) {
  if (portalActive) {
    dns.processNextRequest();
    server.handleClient();
  }

  // New details from the phone: try them
  if (applyCredsAt && now >= applyCredsAt) {
    applyCredsAt = 0;
    WiFi.disconnect();
    WiFi.begin(pendingSsid.c_str(), pendingPass.c_str());
    WiFi.setTxPower(WIFI_TX_POWER);
    connecting = true;
    connectFromPortal = true;
    connectStartedAt = now;
    sessionActive = true;
    sessionStartedAt = now;
    sessNeedTime = sessNeedWeather = true;
    weatherStarted = false;
    clockRequestSync();
    weatherResetFetch();
    Serial.printf("Trying \"%s\"...\n", pendingSsid.c_str());
  }

  bool up = (WiFi.status() == WL_CONNECTED);

  if (up && !wifiConnected) {
    wifiConnected = true;
    connecting = false;
    Serial.printf("WiFi connected! IP %s\n", WiFi.localIP().toString().c_str());
    if (portalActive) stopPortalAt = now + 3000;
    if (connectFromPortal) {              // they work, so remember them
      prefs.putString("ssid", pendingSsid);
      prefs.putString("pass", pendingPass);
    }
    if (connectFromPortal || setupScreen) {
      setupScreen = false;
      react(CONNECTED, 3500);
    }
    connectFromPortal = false;
  } else if (!up && wifiConnected) {
    wifiConnected = false;
    Serial.println("WiFi lost — reconnecting...");
  }

  // Couldn't connect in time
  if (connecting && !up && now - connectStartedAt > CONNECT_TIMEOUT_MS) {
    connecting = false;
    if (connectFromPortal) {
      setupPhase = PHASE_FAILED;      // wrong password? ask again
      setupScreen = true;
      startPortal();
      Serial.println("Couldn't connect — check the password");
    } else if (WIFI_SAVE_MODE) {
      // Saved WiFi not reachable right now: radio off, try again later.
      bool t = sessNeedTime, w = sessNeedWeather;
      radioOff();
      if (t) nextTimeSyncAt = now + SESSION_RETRY_MS;
      if (w) nextWeatherAt  = now + WEATHER_RETRY_MS;
      Serial.println("Saved WiFi not found — will try again later (hold 3 s to change WiFi)");
      if (settingsActive()) {             // you wanted the settings: let you pick another WiFi
        settingsClose(now);
        startPortal();
        setupScreen = true;
        setupPhase = PHASE_WAITING;
      }
    } else {
      // Keep retrying quietly, and open the hotspot in case you want to change it.
      startPortal();
      Serial.println("Saved WiFi not found — retrying, setup hotspot is open too");
    }
  }

  // Nobody is using the hotspot, but there is a saved WiFi: go back to that
  if (portalActive && !connecting && !applyCredsAt && !wifiConnected) {
    if (WiFi.softAPgetStationNum() > 0) portalStartedAt = now;
    if (now - portalStartedAt > PORTAL_IDLE_MS && prefs.getString("ssid", "").length()) wifiDismissSetupScreen();
  }

  if (stopPortalAt && now >= stopPortalAt) {
    stopPortalAt = 0;
    if (wifiConnected) stopPortal();
  }

  // Connected and this session needs the weather: start the download
  if (wifiConnected && sessionActive && sessNeedWeather && !weatherStarted) {
    weatherStarted = true;
    weatherStartFetch();
  }

  // Always-on mode: just refresh the weather on a timer
  if (!WIFI_SAVE_MODE && wifiConnected && now >= nextWeatherAt && !weatherFetchRunning()) {
    weatherStartFetch();
    nextWeatherAt = now + WEATHER_EVERY_MIN * 60000UL;
  }

  // Save mode: jobs done -> radio off until the next check
  if (WIFI_SAVE_MODE && sessionActive && !portalActive && !applyCredsAt && !settingsActive()) {
    bool timeDone    = !sessNeedTime    || clockSyncedThisSession();
    bool weatherDone = !sessNeedWeather || weatherFetchFinished();
    bool timedOut    = now - sessionStartedAt > SESSION_MAX_MS;

    if ((wifiConnected && timeDone && weatherDone) || timedOut) {
      bool t = sessNeedTime, w = sessNeedWeather;
      bool timeOk = clockSyncedThisSession();
      bool wxGood = weatherLastOk();
      radioOff();
      if (t) nextTimeSyncAt = now + (timeOk ? WIFI_RESYNC_HOURS * 3600000UL : SESSION_RETRY_MS);
      if (w) nextWeatherAt  = now + (wxGood ? WEATHER_EVERY_MIN * 60000UL   : WEATHER_RETRY_MS);
      Serial.printf("WiFi off. clock: %s, weather: %s\n",
                    !t ? "-" : timeOk ? "synced" : "failed (retry 15 min)",
                    !w ? "-" : wxGood ? "updated" : "failed (retry 10 min)");
    }
  }

  // Save mode: time for the next quick check (combines jobs that are due)
  if (WIFI_SAVE_MODE && !sessionActive && !portalActive && !alarmRinging()) {
    bool t = nextTimeSyncAt && now >= nextTimeSyncAt;
    bool w = nextWeatherAt  && now >= nextWeatherAt;
    if (t || w) {
      if (t) nextTimeSyncAt = 0;
      if (w) nextWeatherAt  = 0;
      if (!startSession(now, t, w)) {   // WiFi details gone? check again later
        if (t) nextTimeSyncAt = now + SESSION_RETRY_MS;
        if (w) nextWeatherAt  = now + WEATHER_RETRY_MS;
      }
    }
  }

  // Update the instructions when your phone joins the hotspot
  if (setupScreen && (setupPhase == PHASE_WAITING || setupPhase == PHASE_PHONE_JOINED)) {
    setupPhase = WiFi.softAPgetStationNum() > 0 ? PHASE_PHONE_JOINED : PHASE_WAITING;
  }
}

// The alarm is ringing: stop a WiFi check, because it blocks the touch sensor
void wifiMakeQuiet(unsigned long now) {
  if (!WIFI_SAVE_MODE || !sessionActive || portalActive) return;
  if (sessNeedTime)    nextTimeSyncAt = now + 60000;
  if (sessNeedWeather) nextWeatherAt  = now + 60000;
  radioOff();
}

// Settings page: switch WiFi on (or use it if it's already on).
// No WiFi set up yet? Show the setup screen instead.
bool wifiForSettings(unsigned long now) {
  if (wifiConnected) return !portalActive;       // (the hotspot is just closing: try again in a moment)
  if (!portalActive && WIFI_SAVE_MODE && (sessionActive || startSession(now, false, false))) return true;
  startPortal();
  setupScreen = true;
  if (setupPhase != PHASE_CONNECTING) setupPhase = PHASE_WAITING;
  return false;
}

void wifiForget() {
  prefs.remove("ssid");
  prefs.remove("pass");
  radioOff();
  for (int i = 0; i < 50 && WiFi.status() == WL_CONNECTED; i++) delay(20);   // really off before the hotspot starts
  nextTimeSyncAt = 0;
  nextWeatherAt = 0;
  startPortal();
  setupScreen = true;
  setupPhase = PHASE_WAITING;
  Serial.println("WiFi forgotten — setup hotspot is on");
}

bool wifiSetupScreenActive() { return setupScreen; }

// "Tap to skip"
void wifiDismissSetupScreen() {
  setupScreen = false;
  if (!portalActive || wifiConnected || applyCredsAt || (connecting && connectFromPortal)) return;
  if (WIFI_SAVE_MODE && prefs.getString("ssid", "").length()) {     // there's a saved WiFi: keep trying that later
    stopPortal();
    radioOff();
    if (!nextTimeSyncAt) nextTimeSyncAt = millis() + SESSION_RETRY_MS;
    if (!nextWeatherAt)  nextWeatherAt  = millis() + WEATHER_RETRY_MS;
  }
}

// Small "no WiFi" icon on the face while the hotspot is waiting in the background
bool wifiShowOfflineIcon() { return portalActive && !wifiConnected && !setupScreen; }

// A quick background WiFi check is running: touches may be fake, ignore them
bool wifiBusy() { return settingsActive() || (WIFI_SAVE_MODE && sessionActive && !portalActive && !setupScreen); }


// ---------- Setup screen ----------

void drawSetupScreen(unsigned long now, float open) {
  float t = now / 1000.0f;
  float ey = 20 + sinf(t * 2.0f) * 1.5f;

  face.fillScreen(COL_BG);

  // little face on top
  if (setupPhase == PHASE_FAILED) {
    drawEye(48, ey, 14, 18, open);
    drawEye(80, ey, 14, 18, open);
    drawTear(40, ey + 14 + ((now % 1600) / 1600.0f) * 10);
  } else if (setupPhase == PHASE_PHONE_JOINED) {
    drawCurve(48, ey + 3, 7, -5 * open, 2.0f, COL_EYE);
    drawCurve(80, ey + 3, 7, -5 * open, 2.0f, COL_EYE);
  } else {
    drawEye(48, ey, 14, 18, open);
    drawEye(80, ey, 14, 18, open);
  }

  face.setTextDatum(lgfx::top_center);
  face.setTextSize(1);
  face.setFont(&fonts::FreeSansBold9pt7b);

  const int y0 = 42, lh = 19;
  switch (setupPhase) {
    case PHASE_WAITING:
      face.setTextColor(COL_MOUTH);
      face.drawString("Join my WiFi:", FACE_CX, y0 - 5);
      face.drawString("Password:", FACE_CX, y0 + 35);
      face.setTextColor(COL_EYE);
      face.drawString(SETUP_AP_NAME, FACE_CX, y0 + 12);
      face.setTextColor(COL_SUN);
      face.drawString(setupPass, FACE_CX, y0 + 52);
      break;

    case PHASE_PHONE_JOINED:
      face.setTextColor(COL_MOUTH);
      face.drawString("Yay! Now pick", FACE_CX, y0);
      face.drawString("your home", FACE_CX, y0 + lh);
      face.drawString("WiFi", FACE_CX, y0 + lh * 2);
      break;

    case PHASE_CONNECTING: {
      int dots = (now / 400) % 4;
      String msg = "Connecting";
      for (int i = 0; i < dots; i++) msg += ".";
      face.setTextColor(COL_MOUTH);
      face.drawString(msg, FACE_CX, y0 + 8);
      String name = pendingSsid.length() > 14 ? pendingSsid.substring(0, 13) + "~" : pendingSsid;
      face.setTextColor(COL_EYE);
      face.drawString(name, FACE_CX, y0 + 8 + lh + 2);
      break;
    }

    case PHASE_FAILED:
      face.setTextColor(COL_MOUTH);
      face.drawString("Oops! Wrong", FACE_CX, y0);
      face.drawString("password?", FACE_CX, y0 + lh);
      face.setTextColor(COL_EYE);
      face.drawString("Try again", FACE_CX, y0 + lh * 2 + 2);
      break;
  }

  // hint at the bottom
  face.setFont(&fonts::Font0);
  face.setTextColor(COL_ZZZ_DIM);
  face.drawString("tap to skip", FACE_CX, 118);
  face.setTextDatum(lgfx::top_left);

  face.pushSprite(0, 0);
}
