#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "time.h"
#include <DFRobotDFPlayerMini.h>

// ====== Wi-Fi ======
#define HOME_SSID     ""
#define HOME_PASS     ""
#define HOTSPOT_SSID  ""
#define HOTSPOT_PASS  ""

#define HOSTNAME      "AthanClock"
static const uint32_t CONNECT_TIMEOUT_MS = 20000; // 20 sec per network

// ====== Timezone (Germany with DST) ======
static const char* TZ_EU_DE = "CET-1CEST,M3.5.0/02,M10.5.0/03";

// ====== Aladhan (Diyanet method=13) for Erlangen ======
static const char* ALADHAN_URL =
  "https://api.aladhan.com/v1/timingsByCity?city=Erlangen&country=Germany&method=13";

// ====== DFPlayer on Serial2 (GPIO16=RX2, GPIO17=TX2) ======
static const int DF_RX = 16;  // ESP32 RX2  <- DFPlayer TX
static const int DF_TX = 17;  // ESP32 TX2  -> DFPlayer RX
DFRobotDFPlayerMini dfplayer;

// ---------- data ----------
struct PrayerTimes {
  String fajr, sunrise, dhuhr, asr, maghrib, isha; // "HH:MM"
};

PrayerTimes today;
String currentYMD;      // "YYYY-MM-DD"
bool played[5] = {false,false,false,false,false}; // Fajr..Isha

// ---------- Wi-Fi helper ----------
bool connectOne(const char* ssid, const char* pass) {
  Serial.printf("Trying Wi-Fi: %s\n", ssid);

  WiFi.disconnect(true, true);
  delay(100);
  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);

  WiFi.begin(ssid, pass);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < CONNECT_TIMEOUT_MS) {
    delay(250);
    Serial.print('.');
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("Wi-Fi OK (%s), IP: %s\n", ssid, WiFi.localIP().toString().c_str());
    return true;
  }
  Serial.printf("Failed: %s\n", ssid);
  return false;
}

void waitForWiFi() {
  if (connectOne(HOME_SSID, HOME_PASS)) return;
  if (connectOne(HOTSPOT_SSID, HOTSPOT_PASS)) return;

  Serial.println("ERROR: no Wi-Fi available!");
}

// ---------- time ----------
void syncTime() {
  Serial.println("Sync NTP");
  configTzTime(TZ_EU_DE, "pool.ntp.org", "time.nist.gov");
  struct tm t{};
  for (int i=0;i<30;++i) {
    if (getLocalTime(&t)) { Serial.println("Time synced."); return; }
    Serial.print("."); delay(500);
  }
  Serial.println("\nTime sync failed (continuing).");
}

String ymdNow() {
  struct tm tmNow{};
  if (!getLocalTime(&tmNow)) return "";
  char buf[11];
  strftime(buf, sizeof(buf), "%F", &tmNow);
  return String(buf); // YYYY-MM-DD
}

String hmNow() {
  struct tm tmNow{};
  if (!getLocalTime(&tmNow)) return "";
  char buf[6];
  strftime(buf, sizeof(buf), "%H:%M", &tmNow);
  return String(buf); // HH:MM
}

int toMin(String hhmm) { // "HH:MM" -> minutes since midnight
  if (hhmm.length() < 4) return -1;
  int h = hhmm.substring(0,2).toInt();
  int m = hhmm.substring(3,5).toInt();
  return h*60 + m;
}

void printNow() {
  struct tm tmNow{};
  if (getLocalTime(&tmNow)) {
    Serial.print("Now: "); Serial.println(&tmNow, "%F %T %Z");
  }
}

// ---------- fetch prayer times ----------
bool fetchAladhan(PrayerTimes& pt) {
  WiFiClientSecure client; client.setInsecure(); client.setTimeout(15000);
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  http.addHeader("User-Agent", "ESP32 AthanClock");
  http.addHeader("Accept", "application/json");

  Serial.printf("HTTP GET %s\n", ALADHAN_URL);
  if (!http.begin(client, ALADHAN_URL)) {
    Serial.println("  begin() failed"); return false;
  }
  int code = http.GET();
  Serial.printf("  status: %d\n", code);
  if (code != HTTP_CODE_OK) { http.end(); return false; }

  String payload = http.getString();
  http.end();
  Serial.printf("  bytes: %u\n", (unsigned)payload.length());
  if (payload.length() < 50) return false;

  StaticJsonDocument<2048> doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    Serial.print("JSON error: "); Serial.println(err.c_str());
    return false;
  }
  JsonObject tim = doc["data"]["timings"];
  if (tim.isNull()) return false;

  auto clean = [](String &s){
    int sp = s.indexOf(' '); if (sp>0) s = s.substring(0,sp);
  };


  pt.fajr    = tim["Fajr"]    | "";
  pt.sunrise = tim["Sunrise"] | "";
  pt.dhuhr   = tim["Dhuhr"]   | "";
  pt.asr     = tim["Asr"]     | "";
  pt.maghrib = tim["Maghrib"] | "";
  pt.isha    = tim["Isha"]    | "";

  clean(pt.fajr); clean(pt.sunrise); clean(pt.dhuhr);
  clean(pt.asr);  clean(pt.maghrib); clean(pt.isha);
  // ---- TEST OVERRIDE (remove later) ----
  pt.isha = "21:59";
  Serial.println("[TEST] Overriding Isha to 21:59");
  return true;
}

// ---------- audio ----------
bool initDFPlayer() {
  Serial2.begin(9600, SERIAL_8N1, DF_RX, DF_TX);
  if (!dfplayer.begin(Serial2)) {
    Serial.println("DFPlayer not found (check wiring/power/SD).");
    return false;
  }
  dfplayer.volume(20);     // 0..30 — tweak to taste
  dfplayer.EQ(DFPLAYER_EQ_NORMAL);
  Serial.println("DFPlayer online.");
  return true;
}

// Mapping prayer -> track
int trackFor(int prayerIndex) {
  switch (prayerIndex) {
    case 0: return 1; // Fajr -> 001.mp3
    case 1: return 2; // Dhuhr -> 002.mp3
    case 2: return 1; // Asr   -> 001.mp3
    case 3: return 2; // Maghrib -> 002.mp3
    case 4: return 1; // Isha  -> 001.mp3
  }
  return 1;
}

void playAthanTrack(int n) {
  dfplayer.playMp3Folder(n);
  Serial.printf("Playing /mp3/%03d.mp3\n", n);
}

// ---------- main logic ----------
void checkAndPlay() {
  static String lastHM = "";
  String hm = hmNow();
  if (hm == "" || hm == lastHM) return;
  lastHM = hm;

  int nowMin = toMin(hm);
  int prMin[5] = {
    toMin(today.fajr),
    toMin(today.dhuhr),
    toMin(today.asr),
    toMin(today.maghrib),
    toMin(today.isha)
  };

  const char* names[5] = {"Fajr","Dhuhr","Asr","Maghrib","Isha"};

  for (int i=0;i<5;i++) {
    if (prMin[i] >= 0 && nowMin == prMin[i] && !played[i]) {
      Serial.printf(">> %s time! %s\n", names[i], hm.c_str());
      playAthanTrack(trackFor(i));
      played[i] = true;
    }
  }
}

void midnightMaintenance() {
  String ymd = ymdNow();
  if (ymd.length()==0) return;
  if (ymd != currentYMD) {
    currentYMD = ymd;
    memset(played, 0, sizeof(played));
    Serial.printf("\n--- New day %s: fetching prayer times ---\n", currentYMD.c_str());
    if (fetchAladhan(today)) {
      Serial.println("Today's times:");
      Serial.printf("Fajr    %s\n", today.fajr.c_str());
      Serial.printf("Dhuhr   %s\n", today.dhuhr.c_str());
      Serial.printf("Asr     %s\n", today.asr.c_str());
      Serial.printf("Maghrib %s\n", today.maghrib.c_str());
      Serial.printf("Isha    %s\n", today.isha.c_str());
    } else {
      Serial.println("Failed to fetch times for new day (retry hourly).");
    }
  }
}

// --------------------------------
void setup() {
  Serial.begin(115200);
  delay(100);

  waitForWiFi();
  syncTime();

  initDFPlayer();

  currentYMD = ""; // force refresh
  midnightMaintenance();
}

unsigned long lastRetry = 0;

void loop() {
  printNow();
  delay(1000);

  midnightMaintenance();

  if (today.fajr == "" && millis() - lastRetry > 3600ul*1000) {
    lastRetry = millis();
    fetchAladhan(today);
  }

  checkAndPlay();
}
