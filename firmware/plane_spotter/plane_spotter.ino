// Gift 5/24: Plane Spotter. Live planes overhead, wherever it is, on a Waveshare ESP32-C6-LCD-1.47.
// Board: ESP32-C6 (Arduino core 3.x). Libraries: GFX Library for Arduino (Arduino_GFX), ArduinoJson 7, Adafruit NeoPixel.
// Zero wiring: USB-C power only. Copy config.example.h to config.h and put your Wi-Fi in it (config.h is gitignored).
//
// Screens (the device changes state every ~5 s for the camera):
//   OVERHEAD  closest plane: callsign, airline, type, altitude, speed, distance, a bearing arrow, planes in range
//   RADAR     green sweep centred on where it is, every plane a blip, the closest one boxed
// Held back for the second act, BOOT tap: CLOSEST PLANE ALERT, follows the closest plane full screen, tells you which way to
//   look, and the RGB LED pulses cyan, then flashes green when a plane is within 5 km.
// BOOT hold 1.5 s: DEMO mode (realistic YVR traffic, no Wi-Fi needed), so filming never stalls. Hold again to leave it.
// Data: adsb.lol (free, no key), every 6 s; falls back to OpenSky; falls back to demo if both fail.
// Location: the board has no GPS, so it finds itself at boot from its internet connection (ip-api.com, then ipapi.co),
//   keeps the last fix in flash for the next boot, and config.h can pin an exact spot instead (HOME_LAT / HOME_LON).

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Arduino_GFX_Library.h>
#include <Adafruit_NeoPixel.h>
#include <math.h>
#include <Preferences.h>
#include "config.h"    // Wi-Fi name and password. Copy config.example.h to config.h

// ---- Board pins (Waveshare ESP32-C6-LCD-1.47) ----
#define LCD_MOSI 6
#define LCD_SCLK 7
#define LCD_CS   14
#define LCD_DC   15
#define LCD_RST  21
#define LCD_BL   22
#define RGB_PIN  8
#define BOOT_PIN 9

// ---- Home: found at boot, see locate() ----
char adsbUrl[96];
const float LOCK_KM = 5.0;
char openskyUrl[160];
double HOME_LAT = 0, HOME_LON = 0;
char place[24] = "LOCATING";
Preferences prefs;

Arduino_DataBus *bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI, GFX_NOT_DEFINED);
// 172 x 320 IPS ST7789, visible columns start at 34; rotation 1 = landscape 320 x 172
Arduino_GFX *gfx = new Arduino_ST7789(bus, LCD_RST, 1, true, 172, 320, 34, 0, 34, 0);
Arduino_Canvas *cv = nullptr;   // draw off-screen, push once a frame: no flicker on camera
Adafruit_NeoPixel led(1, RGB_PIN, NEO_GRB + NEO_KHZ800);

const int W = 320, H = 172;
#define C_BG     0x0000
#define C_GREEN  0x07E0
#define C_DGREEN 0x0200
#define C_MGREEN 0x0460
#define C_CYAN   0x07FF
#define C_AMBER  0xFD20
#define C_WHITE  0xFFFF
#define C_GREY   0x8410
#define C_RED    0xF800

struct Plane {
  char call[10]; char type[6]; char reg[10];
  float lat, lon, altFt, kt, track, distKm, bearing;
};
const int MAXP = 40;
Plane planes[MAXP];
int nPlanes = 0, closest = -1;
bool demo = false, lockMode = false;
uint8_t screen = 0;               // 0 overhead, 1 radar
uint32_t lastFetch = 0, lastSwap = 0, sweepT0 = 0;
String source = "";

// ---------- maths ----------
float distKm(double la1, double lo1, double la2, double lo2) {
  double p = M_PI / 180, a = 0.5 - cos((la2 - la1) * p) / 2 + cos(la1 * p) * cos(la2 * p) * (1 - cos((lo2 - lo1) * p)) / 2;
  return 12742 * asin(sqrt(a));
}
float bearingDeg(double la1, double lo1, double la2, double lo2) {
  double p = M_PI / 180, y = sin((lo2 - lo1) * p) * cos(la2 * p);
  double x = cos(la1 * p) * sin(la2 * p) - sin(la1 * p) * cos(la2 * p) * cos((lo2 - lo1) * p);
  return fmod(atan2(y, x) / p + 360, 360);
}
const char *compass(float b) {
  static const char *d[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  return d[(int)((b + 22.5) / 45) % 8];
}
const char *airline(const char *call) {
  struct A { const char *p, *n; };
  static const A t[] = {{"ACA", "AIR CANADA"}, {"WJA", "WESTJET"}, {"ROU", "AIR CANADA ROUGE"}, {"JZA", "AIR CANADA JAZZ"},
    {"FLE", "FLAIR"}, {"POE", "PORTER"}, {"TSC", "AIR TRANSAT"}, {"ASA", "ALASKA"}, {"UAL", "UNITED"}, {"DAL", "DELTA"},
    {"AAL", "AMERICAN"}, {"CPA", "CATHAY PACIFIC"}, {"JAL", "JAPAN AIRLINES"}, {"ANA", "ALL NIPPON"}, {"KAL", "KOREAN AIR"},
    {"BAW", "BRITISH AIRWAYS"}, {"KLM", "KLM"}, {"DLH", "LUFTHANSA"}, {"AFR", "AIR FRANCE"}, {"QFA", "QANTAS"},
    {"EVA", "EVA AIR"}, {"CES", "CHINA EASTERN"}, {"CSN", "CHINA SOUTHERN"}, {"PAL", "PHILIPPINE"}, {"FDX", "FEDEX"},
    {"UPS", "UPS"}, {"HAL", "HAWAIIAN"}, {"SWG", "SUNWING"}, {"HRT", "HARBOUR AIR"}, {"PCO", "PAC COASTAL"}};
  for (auto &a : t) if (!strncmp(call, a.p, 3)) return a.n;
  return (call[0] == 'C' && isalpha(call[1])) ? "PRIVATE" : "";
}

void finish() {   // distances, bearings, closest
  closest = -1;
  for (int i = 0; i < nPlanes; i++) {
    planes[i].distKm = distKm(HOME_LAT, HOME_LON, planes[i].lat, planes[i].lon);
    planes[i].bearing = bearingDeg(HOME_LAT, HOME_LON, planes[i].lat, planes[i].lon);
    if (closest < 0 || planes[i].distKm < planes[closest].distKm) closest = i;
  }
}

// ---------- data ----------
bool fetchAdsb() {
  WiFiClientSecure c; c.setInsecure();
  HTTPClient h; h.setTimeout(5000);
  if (!h.begin(c, adsbUrl)) return false;
  int code = h.GET();
  if (code != 200) { h.end(); return false; }
  JsonDocument filter;
  JsonObject f = filter["ac"].add<JsonObject>();
  for (const char *k : {"flight", "t", "r", "lat", "lon", "alt_baro", "gs", "track"}) f[k] = true;
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, h.getStream(), DeserializationOption::Filter(filter));
  h.end();
  if (e) return false;
  nPlanes = 0;
  for (JsonObject a : doc["ac"].as<JsonArray>()) {
    if (nPlanes >= MAXP || a["lat"].isNull()) continue;
    if (a["alt_baro"].is<const char *>()) continue;      // "ground"
    Plane &p = planes[nPlanes++];
    strlcpy(p.call, a["flight"] | "------", sizeof p.call);
    for (char *s = p.call + strlen(p.call) - 1; s >= p.call && *s == ' '; s--) *s = 0;
    strlcpy(p.type, a["t"] | "", sizeof p.type);
    strlcpy(p.reg, a["r"] | "", sizeof p.reg);
    p.lat = a["lat"]; p.lon = a["lon"]; p.altFt = a["alt_baro"] | 0; p.kt = a["gs"] | 0; p.track = a["track"] | 0;
  }
  source = "ADSB.LOL";
  finish();
  return true;
}

bool fetchOpenSky() {
  WiFiClientSecure c; c.setInsecure();
  HTTPClient h; h.setTimeout(6000);
  if (!h.begin(c, openskyUrl)) return false;
  if (h.GET() != 200) { h.end(); return false; }
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, h.getStream());
  h.end();
  if (e) return false;
  nPlanes = 0;
  for (JsonArray s : doc["states"].as<JsonArray>()) {
    if (nPlanes >= MAXP || s[6].isNull() || s[8].as<bool>()) continue;   // no position, or on the ground
    Plane &p = planes[nPlanes++];
    strlcpy(p.call, s[1] | "------", sizeof p.call);
    for (char *t = p.call + strlen(p.call) - 1; t >= p.call && *t == ' '; t--) *t = 0;
    p.type[0] = 0; strlcpy(p.reg, s[0] | "", sizeof p.reg);
    p.lon = s[5]; p.lat = s[6]; p.altFt = (float)(s[7] | 0.0) * 3.281; p.kt = (float)(s[9] | 0.0) * 1.944; p.track = s[10] | 0.0;
  }
  source = "OPENSKY";
  finish();
  return true;
}

// Demo: real YVR shapes. Planes fly straight lines through the 25 NM circle and loop.
struct DemoP { const char *call, *type; float lat0, lon0, track, kt, alt; };
const DemoP DP[] = {
  {"ACA104", "B789", 0.12, -0.16, 115, 290, 11000}, {"WJA715", "B38M", -0.13, 0.24, 290, 260, 8500},
  {"ASA2381", "B739", 0.05, 0.19, 250, 240, 6200}, {"CPA889", "B77W", -0.23, -0.16, 30, 310, 14500},
  {"JZA8146", "DH8D", -0.03, -0.26, 75, 210, 4300}, {"HRT402", "DHC3", 0.01, -0.05, 160, 110, 1800},
  {"FLE501", "B38M", 0.17, 0.09, 200, 280, 9800}};   // offsets from home in degrees, so demo works anywhere
void demoTick() {
  float t = (millis() / 1000.0);
  nPlanes = 0;
  for (auto &d : DP) {
    Plane &p = planes[nPlanes++];
    strlcpy(p.call, d.call, sizeof p.call); strlcpy(p.type, d.type, sizeof p.type); strlcpy(p.reg, "DEMO", sizeof p.reg);
    float nm = fmod(t * d.kt / 3600.0, 50.0) - 25.0;      // -25..25 NM along its track, then loop
    float r = d.track * M_PI / 180;
    p.lat = HOME_LAT + d.lat0 + nm * cos(r) / 60.0;
    p.lon = HOME_LON + d.lon0 + nm * sin(r) / (60.0 * cos(HOME_LAT * M_PI / 180));
    p.altFt = d.alt; p.kt = d.kt; p.track = d.track;
  }
  source = "DEMO";
  finish();
}

// ---------- where am i ----------
bool geoFrom(const char *url, bool tls, const char *latKey, const char *lonKey, const char *cityKey) {
  HTTPClient h; h.setTimeout(5000);
  WiFiClientSecure sc; WiFiClient pc;
  if (tls) { sc.setInsecure(); if (!h.begin(sc, url)) return false; } else if (!h.begin(pc, url)) return false;
  if (h.GET() != 200) { h.end(); return false; }
  JsonDocument d; DeserializationError e = deserializeJson(d, h.getString()); h.end();
  if (e || d[latKey].isNull()) return false;
  HOME_LAT = d[latKey]; HOME_LON = d[lonKey];
  strlcpy(place, d[cityKey] | "HERE", sizeof place);
  for (char *c = place; *c; c++) *c = toupper(*c);
  return true;
}
void locate() {
#if defined(FIXED_LAT) && defined(FIXED_LON)
  HOME_LAT = FIXED_LAT; HOME_LON = FIXED_LON; strlcpy(place, FIXED_NAME, sizeof place); return;   // pinned in config.h
#endif
  bool ok = WiFi.status() == WL_CONNECTED &&
            (geoFrom("http://ip-api.com/json/?fields=lat,lon,city", false, "lat", "lon", "city") ||
             geoFrom("https://ipapi.co/json/", true, "latitude", "longitude", "city"));
  prefs.begin("spotter", false);
  if (ok) { prefs.putDouble("lat", HOME_LAT); prefs.putDouble("lon", HOME_LON); prefs.putString("place", place); }
  else if (prefs.isKey("lat")) { HOME_LAT = prefs.getDouble("lat"); HOME_LON = prefs.getDouble("lon"); strlcpy(place, prefs.getString("place", "LAST FIX").c_str(), sizeof place); }
  else { HOME_LAT = 49.19; HOME_LON = -123.18; strlcpy(place, "YVR (NO FIX)", sizeof place); }   // first boot, offline: the demo needs somewhere
  prefs.end();
}
void buildUrls() {
  snprintf(adsbUrl, sizeof adsbUrl, "https://api.adsb.lol/v2/lat/%.4f/lon/%.4f/dist/%d", HOME_LAT, HOME_LON, RANGE_NM);
  double dl = RANGE_NM / 60.0, dn = dl / cos(HOME_LAT * M_PI / 180);
  snprintf(openskyUrl, sizeof openskyUrl, "https://opensky-network.org/api/states/all?lamin=%.3f&lomin=%.3f&lamax=%.3f&lomax=%.3f",
           HOME_LAT - dl, HOME_LON - dn, HOME_LAT + dl, HOME_LON + dn);
}

void refresh() {
  if (demo) { demoTick(); return; }
  static bool located = false;
  if (WiFi.status() != WL_CONNECTED) { WiFi.reconnect(); demoTick(); source = "NO WIFI: DEMO"; return; }
  if (!located && strstr(place, "NO FIX")) { locate(); buildUrls(); }
  located = true;
  if (!fetchAdsb() && !fetchOpenSky()) { demoTick(); source = "OFFLINE: DEMO"; }
}

// ---------- drawing ----------
void header(const char *title, uint16_t col) {
  cv->setTextColor(col); cv->setTextSize(1); cv->setCursor(6, 5); cv->print(title);
  char b[32]; snprintf(b, sizeof b, "%d IN RANGE", nPlanes);
  cv->setCursor(W - 6 - 6 * strlen(b), 5); cv->print(b);
  cv->drawFastHLine(0, 16, W, C_DGREEN);
  cv->setTextColor(C_GREY); cv->setCursor(6, H - 11); cv->print(source);
  cv->setCursor(W - 6 - 6 * 9, H - 11); cv->print("GIFT 5/24");
}

void arrow(int cx, int cy, int r, float deg, uint16_t col) {
  float a = (deg - 90) * M_PI / 180;
  int tx = cx + r * cos(a), ty = cy + r * sin(a);
  int lx = cx + r * 0.55 * cos(a + 2.5), ly = cy + r * 0.55 * sin(a + 2.5);
  int rx = cx + r * 0.55 * cos(a - 2.5), ry = cy + r * 0.55 * sin(a - 2.5);
  cv->fillTriangle(tx, ty, lx, ly, cx, cy, col); cv->fillTriangle(tx, ty, rx, ry, cx, cy, col);
}

void drawOverhead() {
  header("OVERHEAD NOW", C_GREEN);
  if (closest < 0) { cv->setTextColor(C_GREY); cv->setTextSize(2); cv->setCursor(40, 76); cv->print("CLEAR SKIES"); return; }
  Plane &p = planes[closest];
  cv->setTextColor(C_WHITE); cv->setTextSize(4); cv->setCursor(8, 26); cv->print(p.call);
  cv->setTextColor(C_AMBER); cv->setTextSize(1); cv->setCursor(10, 62); cv->print(airline(p.call));
  if (p.type[0]) { cv->print("  "); cv->print(p.type); }
  char b[24];
  cv->setTextSize(2); cv->setTextColor(C_GREEN);
  snprintf(b, sizeof b, "%5.0f FT", p.altFt); cv->setCursor(8, 82); cv->print(b);
  snprintf(b, sizeof b, "%4.0f KT", p.kt);    cv->setCursor(8, 106); cv->print(b);
  snprintf(b, sizeof b, "%4.1f KM %s", p.distKm, compass(p.bearing)); cv->setCursor(8, 130); cv->print(b);
  int cx = 262, cy = 92;   // bearing compass, where to look
  cv->drawCircle(cx, cy, 40, C_MGREEN); cv->drawCircle(cx, cy, 41, C_DGREEN);
  cv->setTextColor(C_GREY); cv->setTextSize(1); cv->setCursor(cx - 3, cy - 52); cv->print("N");
  arrow(cx, cy, 34, p.bearing, C_CYAN);
}

void drawRadar() {
  char t[40]; snprintf(t, sizeof t, "RADAR  %s", place); header(t, C_GREEN);
  int cx = 160, cy = 92, R = 70;
  for (int r = R / 3; r <= R; r += R / 3) cv->drawCircle(cx, cy, r, C_DGREEN);
  cv->drawFastHLine(cx - R, cy, 2 * R, C_DGREEN); cv->drawFastVLine(cx, cy - R, 2 * R, C_DGREEN);
  float sw = fmod((millis() - sweepT0) / 2500.0 * 360.0, 360.0);   // one turn every 2.5 s
  for (int k = 0; k < 18; k++) {      // fading tail
    float a = (sw - k * 2.0 - 90) * M_PI / 180;
    uint16_t col = k < 3 ? C_GREEN : (k < 9 ? C_MGREEN : C_DGREEN);
    cv->drawLine(cx, cy, cx + R * cos(a), cy + R * sin(a), col);
  }
  for (int i = 0; i < nPlanes; i++) {
    float rr = planes[i].distKm / (RANGE_NM * 1.852) * R;
    if (rr > R) continue;
    float a = (planes[i].bearing - 90) * M_PI / 180;
    int x = cx + rr * cos(a), y = cy + rr * sin(a);
    float age = fmod(sw - planes[i].bearing + 360, 360);          // brighter just after the sweep passes
    uint16_t col = age < 60 ? C_WHITE : (age < 180 ? C_GREEN : C_MGREEN);
    cv->fillCircle(x, y, i == closest ? 3 : 2, col);
    if (i == closest) { cv->drawRect(x - 7, y - 7, 15, 15, C_CYAN); cv->setTextColor(C_CYAN); cv->setCursor(x + 9, y - 3); cv->print(planes[i].call); }
  }
  cv->fillCircle(cx, cy, 2, C_AMBER);
}

void drawLock() {
  bool near = closest >= 0 && planes[closest].distKm <= LOCK_KM;
  header(near ? "CLOSEST PLANE ALERT  LOOK UP" : "CLOSEST PLANE ALERT", near ? C_CYAN : C_GREEN);
  if (closest < 0) return;
  Plane &p = planes[closest];
  uint32_t ms = millis();
  if (near && (ms / 250) % 2) cv->drawRect(2, 19, W - 4, H - 33, C_CYAN);   // flashing frame
  cv->setTextColor(near ? C_CYAN : C_WHITE); cv->setTextSize(3); cv->setCursor(10, 26); cv->print(p.call);
  cv->setTextSize(1); cv->setTextColor(C_AMBER); cv->setCursor(12, 54); cv->print(airline(p.call)); cv->print(" "); cv->print(p.type);
  cv->print(" "); cv->print(p.reg);
  char b[40]; cv->setTextColor(C_GREEN); cv->setTextSize(2);
  snprintf(b, sizeof b, "ALT %5.0f FT", p.altFt); cv->setCursor(10, 72); cv->print(b);
  snprintf(b, sizeof b, "SPD %4.0f KT", p.kt);   cv->setCursor(10, 94); cv->print(b);
  snprintf(b, sizeof b, "HDG %03.0f", p.track);   cv->setCursor(10, 116); cv->print(b);
  cv->setTextColor(near ? C_CYAN : C_WHITE);
  snprintf(b, sizeof b, "LOOK %s %.1f KM", compass(p.bearing), p.distKm); cv->setCursor(10, 140); cv->print(b);
  int cx = 262, cy = 96, r = 46 + (near ? (int)(4 * sin(ms / 120.0)) : 0);
  cv->drawCircle(cx, cy, r, near ? C_CYAN : C_MGREEN);
  cv->drawFastHLine(cx - r - 6, cy, 12, C_CYAN); cv->drawFastHLine(cx + r - 6, cy, 12, C_CYAN);
  cv->drawFastVLine(cx, cy - r - 6, 12, C_CYAN); cv->drawFastVLine(cx, cy + r - 6, 12, C_CYAN);
  arrow(cx, cy, r - 8, p.bearing, near ? C_CYAN : C_GREEN);
}

void ledTick() {
  uint32_t ms = millis();
  bool near = closest >= 0 && planes[closest].distKm <= LOCK_KM;
  if (lockMode && near) {                       // within 5 km: green flash, the "look up" moment
    led.setPixelColor(0, (ms / 150) % 2 ? led.Color(0, 255, 60) : led.Color(0, 40, 10));
  } else if (lockMode) {                        // locked: slow cyan breathe
    uint8_t v = 20 + 110 * (0.5 + 0.5 * sin(ms / 400.0));
    led.setPixelColor(0, led.Color(0, v, v));
  } else {                                      // radar ping when the sweep passes the closest plane
    float sw = fmod((ms - sweepT0) / 2500.0 * 360.0, 360.0);
    bool ping = screen == 1 && closest >= 0 && fabs(fmod(sw - planes[closest].bearing + 540, 360) - 180) < 8;
    led.setPixelColor(0, ping ? led.Color(0, 120, 30) : led.Color(0, 6, 2));
  }
  led.show();
}

void bootAnim() {   // a radar ping across the screen, then the title
  for (int r = 0; r < 190; r += 6) {
    cv->fillScreen(C_BG);
    cv->drawCircle(W / 2, H / 2, r, C_GREEN); cv->drawCircle(W / 2, H / 2, r / 2, C_DGREEN);
    cv->flush(); led.setPixelColor(0, led.Color(0, r / 2, r / 6)); led.show(); delay(12);
  }
  cv->fillScreen(C_BG);
  cv->setTextColor(C_GREEN); cv->setTextSize(3); cv->setCursor(34, 58); cv->print("PLANE SPOTTER");
  cv->setTextColor(C_GREY); cv->setTextSize(1); cv->setCursor(92, 98); cv->print("LIVE ADS-B  ANY SKY");
  cv->flush(); delay(900);
}

// ---------- button: tap = lock on/off, hold 1.5 s = demo on/off ----------
void buttonTick() {
  static uint32_t down = 0; static bool held = false;
  bool pressed = digitalRead(BOOT_PIN) == LOW;
  if (pressed && !down) { down = millis(); held = false; }
  if (pressed && down && !held && millis() - down > 1500) {
    held = true; demo = !demo; lastFetch = 0;
    led.setPixelColor(0, demo ? led.Color(120, 60, 0) : led.Color(0, 0, 120)); led.show(); delay(200);
  }
  if (!pressed && down) {
    if (!held && millis() - down > 30) { lockMode = !lockMode; lastSwap = millis(); }
    down = 0;
  }
}

void setup() {
  pinMode(BOOT_PIN, INPUT_PULLUP);
  pinMode(LCD_BL, OUTPUT); digitalWrite(LCD_BL, HIGH);
  led.begin(); led.setBrightness(180); led.show();
  gfx->begin(80000000);
  cv = new Arduino_Canvas(W, H, gfx);
  cv->begin();
  bootAnim();
  WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) delay(250);   // up to 10 s, then demo until Wi-Fi comes
  locate(); buildUrls();
  sweepT0 = millis();
  refresh(); lastFetch = millis(); lastSwap = millis();
}

void loop() {
  buttonTick();
  uint32_t now = millis();
  bool offline = source.endsWith("DEMO");
  if (!demo && now - lastFetch > 6000) { refresh(); lastFetch = now; }   // live, or retry live when offline
  else if (demo || offline) { String s = source; demoTick(); if (!demo) source = s; }   // demo planes move every frame
  if (!lockMode && now - lastSwap > 5000) { screen ^= 1; lastSwap = now; }
  cv->fillScreen(C_BG);
  if (lockMode) drawLock(); else if (screen == 0) drawOverhead(); else drawRadar();
  cv->flush();
  ledTick();
  delay(15);
}
