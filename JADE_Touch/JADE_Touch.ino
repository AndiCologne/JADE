// JADE Touch – Just another DevicE, for the Freenove ESP32-S3 Display FNK0104B
// (2.8" 320x240 ILI9341, FT6336U capacitive touch, ES8311 audio codec with speaker).
// Same pages as JADE on the ESP8266: DSL line speed (FRITZ!Box UPnP), internet latency and last outage, current
// weather, 3-day forecast, rain countdown (Open-Meteo), sun, public transport departures (Transitous / MOTIS),
// waste collection dates (AWB Köln), world news (tagesschau), QR code to the settings page, DAX and NASDAQ
// Composite (Yahoo Finance), clock. New: swipe between pages, "Vorlesen" button reads the page aloud
// (German neural voice from the JADE speech service on the local network, see README).
// Web settings at http://jade-touch.local (iOS Settings style). WLAN setup via hotspot "JADE-Touch-Setup".
// Firmware updates over WLAN with ArduinoOTA (password in secrets.h).

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <Wire.h>
#include <ESP_I2S.h>
#include <LovyanGFX.hpp>
#include <U8g2lib.h>  // font data only
#include <time.h>
#include "es8311.h"
#include "types.h"
#include "web.h"
#if __has_include("secrets.h")
#include "secrets.h"  // not in git: #define OTA_PASSWORD "..."
#endif
#ifndef OTA_PASSWORD
#define OTA_PASSWORD ""
#endif

// ---------------- hardware ----------------
#define TFT_MOSI 11
#define TFT_SCLK 12
#define TFT_MISO 13
#define TFT_CS   10
#define TFT_DC   46
#define TFT_BL   45
#define I2C_SDA  16
#define I2C_SCL  15
#define TP_RST   18
#define TP_ADDR  0x38
#define I2S_MCK  4
#define I2S_BCK  5
#define I2S_WS   7
#define I2S_DOUT 8
#define I2S_DIN  6   // microphone (ES8311 ADC)
#define AMP_EN   1   // LOW = amplifier on
#define LED_PIN  42

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 panel;
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;
public:
  LGFX() {
    { auto c = bus.config();
      c.spi_host = SPI2_HOST; c.spi_mode = 0; c.freq_write = 40000000; c.freq_read = 16000000;
      c.pin_sclk = TFT_SCLK; c.pin_mosi = TFT_MOSI; c.pin_miso = TFT_MISO; c.pin_dc = TFT_DC;
      c.dma_channel = SPI_DMA_CH_AUTO;
      bus.config(c); panel.setBus(&bus); }
    { auto c = panel.config();
      c.pin_cs = TFT_CS; c.pin_rst = -1; c.pin_busy = -1; c.panel_width = 240; c.panel_height = 320;
      c.invert = true; c.rgb_order = false; c.readable = true; c.bus_shared = false;
      panel.config(c); }
    { auto c = light.config();
      c.pin_bl = TFT_BL; c.invert = false; c.freq = 20000; c.pwm_channel = 7;
      light.config(c); panel.setLight(&light); }
    setPanel(&panel);
  }
};

LGFX tft;
LGFX_Sprite sA(&tft), sB(&tft);
LGFX_Sprite *cur = &sA, *nxt = &sB;  // cur = what the screen shows, nxt = page being slid in
LGFX_Sprite *G = &sA;                // drawing target
I2SClass i2s;
WebServer server(80);
Preferences prefs;
SemaphoreHandle_t mtx;
struct Lock { Lock() { xSemaphoreTakeRecursive(mtx, portMAX_DELAY); } ~Lock() { xSemaphoreGiveRecursive(mtx); } };

const int W = 320, H = 240, FOOT = 204;
const char *HOSTNAME = "jade-touch";
const char *AP_NAME = "JADE-Touch-Setup";
const char *FW_VERSION = "1.0";
const char *TZ_BERLIN = "CET-1CEST,M3.5.0,M10.5.0/3";
const unsigned long DSL_EVERY = 10UL * 60000, WX_EVERY = 10UL * 60000, QUOTE_EVERY = 2UL * 60000, DEP_EVERY = 60000, WASTE_EVERY = 3UL * 3600000,
                    NET_EVERY = 30000, NEWS_EVERY = 15UL * 60000, RETRY = 60000;
const char *NEWS_URL = "https://www.tagesschau.de/ausland/index~rss2.xml";  // world news, editorial order
// Breaking news: the small "new stories" check of the tagesschau app (about 260 bytes). Its "breakingNews" list is empty
// unless there is an Eilmeldung. The tagesschau API allows at most 60 requests an hour, private use only.
const char *BREAK_URL = "https://www.tagesschau.de/api2u/newStoriesCount?state=";
const char *HOME_URL = "https://www.tagesschau.de/api2u/homepage";  // only read when there is breaking news
const unsigned long BREAK_EVERY = 2UL * 60000, BREAK_HOLD = 60000, BREAK_MAX = 3UL * 3600000;
const int NEWS_N = 3;
const int MAX_STOPS = 3;

// New pages go at the end of the enum so saved keys stay valid; the display order is cfg.order.
enum { P_DSL, P_NET, P_NOW, P_DAYS, P_RAIN, P_DEP, P_WASTE, P_NEWS1, P_NEWS2, P_NEWS3, P_DAX, P_NDQ, P_QR, P_CLOCK, P_SUN, P_BREAK, P_COUNT };
const char *const PAGE_KEY[P_COUNT] = {"dsl", "net", "now", "days", "rain", "dep", "waste", "news1", "news2", "news3", "dax", "ndq", "qr",
                                       "clock", "sun", "break"};
const char *const PAGE_NAME[P_COUNT] = {"DSL-Leitung", "Internet", "Wetter aktuell", "3-Tage-Vorhersage", "Regen", "Abfahrten",
                                        "Müllabfuhr", "Nachricht 1", "Nachricht 2", "Nachricht 3", "DAX", "NASDAQ Composite", "QR-Code für Einstellungen",
                                        "Uhrzeit und Datum", "Sonne", "Eilmeldung"};
const uint8_t DEFAULT_ORDER[P_COUNT] = {P_BREAK, P_CLOCK, P_DSL, P_NET, P_NOW, P_DAYS, P_RAIN, P_SUN, P_DEP, P_WASTE,
                                        P_NEWS1, P_NEWS2, P_NEWS3, P_DAX, P_NDQ, P_QR};
const int WASTE_N = 3;
const char *const WASTE_TYPE[WASTE_N] = {"grey", "wertstoff", "blue"};  // AWB Köln bin types
const char *const WASTE_NAME[WASTE_N] = {"Restmüll", "Gelbe Tonne", "Altpapier"};
const char *const WDAY[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
const char *const WDAY_LONG[7] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
const char *const MONTH[12] = {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember"};

// voices offered by the JADE speech service (jade_tts.py)
const char *const VOICE_ID[] = {"de-DE-TanjaNeural", "en-US-AvaMultilingualNeural", "en-US-EmmaMultilingualNeural", "de-AT-IngridNeural",
                                "de-CH-LeniNeural"};
const char *const VOICE_NAME[] = {"Tanja", "Ava (mehrsprachig)", "Emma (mehrsprachig)", "Ingrid (Österreich)", "Leni (Schweiz)"};
const int VOICE_N = 5;

// ---------------- colours and fonts (dark iOS style) ----------------
const uint32_t C_BG = 0x000000, C_LBL = 0xFFFFFF, C_SEC = 0x8E8E93, C_TER = 0x48484A, C_CELL = 0x1C1C1E, C_CELL2 = 0x2C2C2E,
               C_BLUE = 0x0A84FF, C_GREEN = 0x30D158, C_RED = 0xFF453A, C_YELLOW = 0xFFD60A, C_ORANGE = 0xFF9F0A,
               C_CLOUD = 0xD1D1D6, C_MOON = 0xE5E5EA;
static const lgfx::U8g2font fR11(u8g2_font_fur11_tf), fR14(u8g2_font_fur14_tf), fR17(u8g2_font_fur17_tf), fR20(u8g2_font_fur20_tf),
    fB11(u8g2_font_fub11_tf), fB14(u8g2_font_fub14_tf), fB17(u8g2_font_fub17_tf), fB20(u8g2_font_fub20_tf), fB25(u8g2_font_fub25_tf),
    fB30(u8g2_font_fub30_tf), fB35(u8g2_font_fub35_tf), fB42(u8g2_font_fub42_tf), fN49(u8g2_font_fub49_tn),
    fClock(u8g2_font_logisoso78_tn);

// ---------------- configuration ----------------
struct Config {
  bool pages[P_COUNT];
  uint8_t order[P_COUNT];
  uint8_t secs[P_COUNT];             // display time per page in seconds, 2..60
  uint8_t contrast = 200;            // backlight 0..255
  String place = "Köln";
  float lat = 50.941, lon = 6.958;   // Köln, city centre (change in the web interface)
  String router = "";                // empty = default gateway (FRITZ!Box)
  Stop stops[MAX_STOPS];
  uint8_t nStops = 0;
  bool night = true;
  uint8_t nightFrom = 22, nightTo = 6, nightBr = 10;
  bool nightOff = false;
  String depTitle = "";
  String wStreet = "", wNo = "", wAdd = "", wLabel = "";
  String tts = "";                   // JADE speech service, e.g. http://raspberrypi.local:8765
  String voice = "de-DE-TanjaNeural";
  uint8_t vol = 70;                  // 0..100
  bool autoRead = false;             // read every page aloud when it appears
  bool sby = true;                   // standby: display off after the pages were shown cfg.cycles times
  uint8_t sens = 7;                  // microphone wake-up sensitivity 0 (off, touch only) .. 10
  uint8_t cycles = 1;                // runs through all pages before standby, 1..10
  bool alarm = true;                 // rising warning tone for breaking news (never at night)
} cfg;

void stopsFromJson(JsonArrayConst a) {
  cfg.nStops = 0;
  for (JsonObjectConst o : a) {
    if (cfg.nStops >= MAX_STOPS) break;
    String id = o["id"] | "";
    if (!id.length() || id.length() > 80) continue;
    Stop &s = cfg.stops[cfg.nStops++];
    s.id = id;
    s.line = String(o["line"] | "").substring(0, 6);
    s.name = String(o["name"] | "").substring(0, 32);
    s.to = String(o["to"] | "").substring(0, 60);
  }
}

void stopsToJson(JsonArray a) {
  for (int i = 0; i < cfg.nStops; i++) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = cfg.stops[i].id; o["line"] = cfg.stops[i].line; o["name"] = cfg.stops[i].name; o["to"] = cfg.stops[i].to;
  }
}

int pageByKey(const String &k) {
  for (int i = 0; i < P_COUNT; i++) if (k == PAGE_KEY[i]) return i;
  return -1;
}

// "clock,dsl,..." -> cfg.order; unknown keys are ignored, pages missing from the list keep their default place
void setOrder(const String &keys) {
  uint8_t out[P_COUNT];
  bool used[P_COUNT] = {};
  int n = 0;
  for (int a = 0; a < (int)keys.length();) {
    int b = keys.indexOf(',', a);
    if (b < 0) b = keys.length();
    String k = keys.substring(a, b);
    k.trim();
    int p = pageByKey(k);
    if (p >= 0 && !used[p]) { out[n++] = p; used[p] = true; }
    a = b + 1;
  }
  for (int i = 0; i < P_COUNT; i++) {
    int p = DEFAULT_ORDER[i];
    if (used[p]) continue;
    int at = 0;
    if (i > 0)
      for (int j = 0; j < n; j++) if (out[j] == DEFAULT_ORDER[i - 1]) at = j + 1;
    for (int j = n; j > at; j--) out[j] = out[j - 1];
    out[at] = p; n++; used[p] = true;
  }
  memcpy(cfg.order, out, sizeof out);
}

void loadConfig() {
  for (int i = 0; i < P_COUNT; i++) { cfg.secs[i] = 7; cfg.pages[i] = true; cfg.order[i] = DEFAULT_ORDER[i]; }
  prefs.begin("jade", true);
  String s = prefs.getString("cfg", "");
  prefs.end();
  JsonDocument d;
  if (!s.length() || deserializeJson(d, s)) return;
  for (int i = 0; i < P_COUNT; i++) cfg.pages[i] = d["pages"][PAGE_KEY[i]] | true;
  for (int i = 0; i < P_COUNT; i++) cfg.secs[i] = constrain((int)(d["secs"][PAGE_KEY[i]] | 7), 2, 60);
  if (d["order"].is<JsonArray>()) {
    String keys;
    for (JsonVariantConst k : d["order"].as<JsonArrayConst>()) keys += String(k.as<const char *>()) + ",";
    setOrder(keys);
  }
  cfg.contrast = d["contrast"] | cfg.contrast;
  cfg.place = d["place"] | cfg.place.c_str();
  cfg.lat = d["lat"] | cfg.lat;
  cfg.lon = d["lon"] | cfg.lon;
  cfg.router = d["router"] | cfg.router.c_str();
  stopsFromJson(d["stops"]);
  cfg.night = d["night"] | cfg.night;
  cfg.nightFrom = (d["nightFrom"] | (int)cfg.nightFrom) % 24;
  cfg.nightTo = (d["nightTo"] | (int)cfg.nightTo) % 24;
  cfg.nightBr = d["nightBr"] | cfg.nightBr;
  cfg.nightOff = d["nightOff"] | cfg.nightOff;
  cfg.depTitle = d["depTitle"] | "";
  cfg.wStreet = d["wStreet"] | ""; cfg.wNo = d["wNo"] | ""; cfg.wAdd = d["wAdd"] | ""; cfg.wLabel = d["wLabel"] | "";
  cfg.tts = d["tts"] | "";
  cfg.voice = d["voice"] | cfg.voice.c_str();
  cfg.vol = d["vol"] | cfg.vol;
  cfg.autoRead = d["autoRead"] | false;
  cfg.sby = d["sby"] | cfg.sby;
  cfg.sens = min(10, (int)(d["sens"] | (int)cfg.sens));
  cfg.cycles = constrain((int)(d["cycles"] | (int)cfg.cycles), 1, 10);
  cfg.alarm = d["alarm"] | cfg.alarm;
}

void saveConfig() {
  JsonDocument d;
  for (int i = 0; i < P_COUNT; i++) d["pages"][PAGE_KEY[i]] = cfg.pages[i];
  for (int i = 0; i < P_COUNT; i++) d["secs"][PAGE_KEY[i]] = cfg.secs[i];
  for (int i = 0; i < P_COUNT; i++) d["order"].add(PAGE_KEY[cfg.order[i]]);
  d["contrast"] = cfg.contrast;
  d["place"] = cfg.place; d["lat"] = cfg.lat; d["lon"] = cfg.lon; d["router"] = cfg.router;
  stopsToJson(d["stops"].to<JsonArray>());
  d["night"] = cfg.night; d["nightFrom"] = cfg.nightFrom; d["nightTo"] = cfg.nightTo;
  d["nightBr"] = cfg.nightBr; d["nightOff"] = cfg.nightOff;
  d["depTitle"] = cfg.depTitle;
  d["wStreet"] = cfg.wStreet; d["wNo"] = cfg.wNo; d["wAdd"] = cfg.wAdd; d["wLabel"] = cfg.wLabel;
  d["tts"] = cfg.tts; d["voice"] = cfg.voice; d["vol"] = cfg.vol; d["autoRead"] = cfg.autoRead;
  d["sby"] = cfg.sby; d["sens"] = cfg.sens; d["cycles"] = cfg.cycles; d["alarm"] = cfg.alarm;
  String s;
  serializeJson(d, s);
  prefs.begin("jade", false);
  prefs.putString("cfg", s);
  prefs.end();
}

// ---------------- data (written by the fetch task, read by the UI; guarded by mtx) ----------------
DslData dsl;
WxData wx;
Quote quotes[2] = {{"DAX", "%5EGDAXI", "Der DAX", false, 0, "", 0, 0, 0, {}},
                   {"NASDAQ Comp.", "%5EIXIC", "Der NASDAQ Composite", false, 0, "", 0, 0, 0, {}}};
Departures deps[MAX_STOPS];
WasteData waste;
NetData net;
NewsData news;
BreakData brk;
volatile bool brkAlert = false;  // a new breaking news item has arrived: show it, sound the tone
int detailPage = -1;             // news page whose detail view (teaser text) is open
volatile unsigned long nextBreak = 5000, nextNet = 0, nextNews = 0, nextDsl = 0, nextWx = 0, nextWaste = 0, nextQuote[2] = {0, 0}, nextDep[MAX_STOPS] = {0, 0, 0};

bool clockValid() { return time(nullptr) > 1700000000; }
String hhmm(time_t t) { char b[6]; strftime(b, sizeof b, "%H:%M", localtime(&t)); return b; }

long xmlLong(const String &s, const char *tag) {
  String open = String("<") + tag + ">";
  int i = s.indexOf(open);
  return i < 0 ? -1 : s.substring(i + open.length()).toInt();
}

String urlEncode(const String &s) {
  String o;
  for (char ch : s) {
    if (isalnum((unsigned char)ch) || strchr("-_.~:", ch)) o += ch;
    else { char b[4]; snprintf(b, sizeof b, "%%%02X", (uint8_t)ch); o += b; }
  }
  return o;
}

String routerHost() { Lock l; return cfg.router.length() ? cfg.router : WiFi.gatewayIP().toString(); }

// FRITZ!Box UPnP (IGD) call without login. Returns the response body, or "" with err set.
String soap(const char *control, const char *service, const char *action, String &err) {
  WiFiClient c;
  HTTPClient h;
  h.setTimeout(5000);
  if (!h.begin(c, "http://" + routerHost() + ":49000/igdupnp/control/" + control)) { err = "Adresse ungültig"; return ""; }
  h.addHeader("Content-Type", "text/xml; charset=\"utf-8\"");
  h.addHeader("SoapAction", String(service) + "#" + action);
  int code = h.POST(String("<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                           "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:") +
                    action + " xmlns:u=\"" + service + "\"/></s:Body></s:Envelope>");
  if (code != 200) { err = "HTTP " + String(code); h.end(); return ""; }
  String r = h.getString();
  h.end();
  return r;
}

// Latency: time of a TCP handshake to Cloudflare's 1.1.1.1 (one round trip, WLAN included); best of three.
int measureLatency() {
  int best = -1;
  for (int k = 0; k < 3; k++) {
    WiFiClient c;
    unsigned long t0 = micros();
    if (c.connect(IPAddress(1, 1, 1, 1), 80, 1500)) {
      int ms = (micros() - t0 + 500) / 1000;
      if (best < 0 || ms < best) best = ms;
    }
    c.stop();
    delay(5);
  }
  return best;
}

bool fetchNet() {
  int ms = measureLatency();
  String err, r = soap("WANIPConn1", "urn:schemas-upnp-org:service:WANIPConnection:1", "GetStatusInfo", err);
  Lock l;
  net.ms = ms;
  if (ms >= 0) {
    if (net.n == 40) { memmove(net.hist, net.hist + 1, 39 * sizeof net.hist[0]); net.n--; }
    net.hist[net.n++] = ms;
  }
  if (!r.length()) { net.err = err; net.has = ms >= 0; if (net.has) net.okMs = millis(); return false; }
  bool online = r.indexOf("<NewConnectionStatus>Connected<") >= 0;
  long up = xmlLong(r, "NewUptime");
  time_t now = clockValid() ? time(nullptr) : 0;
  if (now) {
    if (online && up >= 0) {
      time_t since = now - up;
      if (!net.online) { net.lastOut = net.since; net.lastOutSecs = since - net.since; }
      else if (net.since && since > net.since + 120) { net.lastOut = since; net.lastOutSecs = -1; }
      net.since = since;
    } else if (!online && net.online) net.since = now;
  }
  net.online = online;
  net.has = true; net.okMs = millis(); net.err = "";
  return true;
}

// The fonts cover Latin-1 only
void typographyToLatin1(String &t) {
  const char *const from[] = {"„", "“", "”", "‚", "‘", "’", "–", "—", "…", "\xC2\xA0", "&quot;", "&amp;", "&apos;", "&#39;", "&lt;", "&gt;"};
  const char *const to[] = {"\"", "\"", "\"", "'", "'", "'", "-", "-", "...", " ", "\"", "&", "'", "'", "<", ">"};
  for (unsigned k = 0; k < sizeof from / sizeof from[0]; k++) t.replace(from[k], to[k]);
  t.trim();
}

template <class T> bool fail(T &d, const String &err) { Lock l; d.err = err; return false; }

bool fetchNews() {
  WiFiClientSecure c;
  c.setInsecure();  // public, read-only data
  HTTPClient h;
  h.useHTTP10(true);
  h.setTimeout(10000);
  h.setUserAgent("JADE/2 (+https://github.com/AndiCologne/JADE)");
  if (!h.begin(c, NEWS_URL)) return fail(news, "Adresse ungültig");
  int code = h.GET();
  if (code != 200) { h.end(); return fail(news, "HTTP " + String(code)); }
  auto *st = h.getStreamPtr();
  String title[NEWS_N], tm[NEWS_N], text[NEWS_N], tag, buf;
  int n = 0, capture = 0;  // 1 = title, 2 = pubDate, 3 = description (teaser)
  bool inItem = false, inTag = false;
  unsigned long deadline = millis() + 15000;
  uint8_t b[256];
  while (n < NEWS_N && (long)(millis() - deadline) < 0 && (st->connected() || st->available())) {
    int len = st->available();
    if (len <= 0) { delay(2); continue; }
    len = st->read(b, min(len, (int)sizeof b));
    for (int i = 0; i < len && n < NEWS_N; i++) {
      char ch = b[i];
      if (inTag) {
        if (ch == '>') {
          inTag = false;
          if (tag == "item") inItem = true;
          else if (tag == "/item") { if (inItem && title[n].length()) n++; inItem = false; }
          else if (inItem && tag == "title") { capture = 1; buf = ""; }
          else if (inItem && tag == "pubDate") { capture = 2; buf = ""; }
          else if (inItem && tag == "description") { capture = 3; buf = ""; }
          else if (tag == "/description" && capture == 3) { text[n] = buf; capture = 0; }
          else if (tag == "/title" && capture == 1) { title[n] = buf; capture = 0; }
          else if (tag == "/pubDate" && capture == 2) { int k = buf.indexOf(':'); if (k >= 2) tm[n] = buf.substring(k - 2, k + 3); capture = 0; }
        } else if (tag.length() < 12) tag += ch;
      } else if (ch == '<') { inTag = true; tag = ""; }
      else if (capture && buf.length() < (capture == 3 ? 900u : 300u)) buf += ch;
    }
  }
  h.end();
  if (n == 0) return fail(news, "Keine Meldungen");
  Lock l;
  for (int k = 0; k < n; k++) {
    typographyToLatin1(title[k]); typographyToLatin1(text[k]);
    int von = text[k].lastIndexOf(". Von ");  // the author ("Von M. Behrendt.") is left out
    if (von > 0 && text[k].length() - von < 50) text[k] = text[k].substring(0, von + 1);
    news.title[k] = title[k]; news.time[k] = tm[k]; news.text[k] = text[k];
  }
  news.n = n; news.has = true; news.okMs = millis(); news.err = "";
  return true;
}

String firstStr(JsonVariantConst o, std::initializer_list<const char *> keys) {
  for (const char *k : keys) { const char *v = o[k].as<const char *>(); if (v && *v) return v; }
  return "";
}

// The fields of the "breakingNews" entries are not documented. So the item marked breakingNews in the homepage feed
// is preferred (documented fields); the entry itself is the fallback.
bool fetchBreakingDetails(String &id, String &title, String &text, String &tm) {
  WiFiClientSecure c;
  c.setInsecure();
  HTTPClient h;
  h.useHTTP10(true);
  h.setTimeout(15000);
  h.setUserAgent("JADE/2 (+https://github.com/AndiCologne/JADE)");
  if (!h.begin(c, HOME_URL)) return false;
  if (h.GET() != 200) { h.end(); return false; }
  JsonDocument filter;
  JsonObject f = filter["news"].add<JsonObject>();
  for (const char *k : {"sophoraId", "title", "firstSentence", "date", "breakingNews"}) f[k] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream(), DeserializationOption::Filter(filter));
  h.end();
  if (e) return false;
  for (JsonObjectConst o : d["news"].as<JsonArrayConst>()) {
    if (!(o["breakingNews"] | false)) continue;
    id = firstStr(o, {"sophoraId"}); title = firstStr(o, {"title"}); text = firstStr(o, {"firstSentence"});
    String dt = firstStr(o, {"date"});
    tm = dt.length() >= 16 ? dt.substring(11, 16) : "";
    return title.length() > 0;
  }
  return false;
}

bool fetchBreaking() {
  static String lastKey;  // the raw list, so the homepage is only read once per breaking news item
  WiFiClientSecure c;
  c.setInsecure();
  HTTPClient h;
  h.useHTTP10(true);
  h.setTimeout(10000);
  h.setUserAgent("JADE/2 (+https://github.com/AndiCologne/JADE)");
  if (!h.begin(c, BREAK_URL)) return fail(brk, "Adresse ungültig");
  int code = h.GET();
  if (code != 200) { h.end(); return fail(brk, "HTTP " + String(code)); }
  JsonDocument filter;
  filter["breakingNews"] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream(), DeserializationOption::Filter(filter));
  h.end();
  if (e) return fail(brk, "Antwort unlesbar");
  JsonArrayConst list = d["breakingNews"].as<JsonArrayConst>();
  if (list.isNull() || list.size() == 0) {
    Lock l;
    if (!brk.test) brk.active = false;
    lastKey = "";
    brk.has = true; brk.okMs = millis(); brk.err = "";
    return true;
  }
  String key;
  serializeJson(list, key);
  if (key == lastKey) { Lock l; brk.has = true; brk.okMs = millis(); brk.err = ""; return true; }
  JsonVariantConst first = list[0];
  String id, title, text, tm;
  if (first.is<const char *>()) id = first.as<const char *>();
  else {
    id = firstStr(first, {"sophoraId", "id", "externalId", "shareURL", "url"});
    title = firstStr(first, {"title", "headline", "topline", "text"});
    text = firstStr(first, {"firstSentence", "shorttext", "teaser", "description"});
    String dt = firstStr(first, {"date", "timestamp", "time"});
    if (dt.length() >= 16) tm = dt.substring(11, 16);
  }
  String hid, ht, hx, htm;
  if (fetchBreakingDetails(hid, ht, hx, htm)) { title = ht; text = hx; tm = htm; if (hid.length()) id = hid; }
  if (!title.length()) { title = "Eilmeldung"; text = "Mehr auf tagesschau.de"; }
  if (!id.length()) id = title;
  typographyToLatin1(title); typographyToLatin1(text);
  lastKey = key;
  Preferences pr;  // remember which item was announced, so a restart does not sound the tone again
  pr.begin("jade", false);
  bool isNew = pr.getString("brk", "") != id;
  if (isNew) pr.putString("brk", id);
  pr.end();
  Lock l;
  if (!brk.active || brk.id != id) brk.since = millis();
  brk.id = id; brk.title = title; brk.text = text; brk.time = tm.length() ? tm : (clockValid() ? hhmm(time(nullptr)) : String(""));
  brk.active = true; brk.test = false;
  brk.has = true; brk.okMs = millis(); brk.err = "";
  if (isNew) brkAlert = true;
  return true;
}

bool fetchDsl() {
  String err, r = soap("WANCommonIFC1", "urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1", "GetCommonLinkProperties", err);
  if (!r.length()) return fail(dsl, err);
  long down = xmlLong(r, "NewLayer1DownstreamMaxBitRate"), up = xmlLong(r, "NewLayer1UpstreamMaxBitRate");
  if (down <= 0 || up <= 0) return fail(dsl, "keine Werte");
  Lock l;
  dsl.down = down / 1e6; dsl.up = up / 1e6; dsl.has = true; dsl.okMs = millis(); dsl.err = "";
  return true;
}

bool fetchWeather() {
  float lat, lon;
  { Lock l; lat = cfg.lat; lon = cfg.lon; }
  WiFiClient c;
  HTTPClient h;
  h.setTimeout(8000);
  h.useHTTP10(true);
  String url = "http://api.open-meteo.com/v1/forecast?latitude=" + String(lat, 4) + "&longitude=" + String(lon, 4) +
               "&current=temperature_2m,weather_code,is_day"
               "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
               "&minutely_15=precipitation&forecast_minutely_15=96&forecast_days=3&timezone=Europe%2FBerlin&timeformat=unixtime";
  if (!h.begin(c, url)) return fail(wx, "Adresse ungültig");
  int code = h.GET();
  if (code != 200) { h.end(); return fail(wx, "HTTP " + String(code)); }
  JsonDocument f;
  f["current"]["temperature_2m"] = true; f["current"]["weather_code"] = true; f["current"]["is_day"] = true;
  f["daily"]["time"] = true; f["daily"]["weather_code"] = true; f["daily"]["temperature_2m_max"] = true;
  f["daily"]["temperature_2m_min"] = true; f["daily"]["precipitation_probability_max"] = true;
  f["minutely_15"]["time"] = true; f["minutely_15"]["precipitation"] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream(), DeserializationOption::Filter(f));
  h.end();
  if (e || d["current"]["temperature_2m"].isNull()) return fail(wx, "Antwort unlesbar");
  WxData w;
  w.temp = d["current"]["temperature_2m"];
  w.code = d["current"]["weather_code"] | 0;
  w.isDay = (d["current"]["is_day"] | 1) == 1;
  for (int i = 0; i < 3; i++) {
    w.dayT[i] = d["daily"]["time"][i] | 0L;
    w.dayCode[i] = d["daily"]["weather_code"][i] | 0;
    w.dayHi[i] = d["daily"]["temperature_2m_max"][i] | 0.0f;
    w.dayLo[i] = d["daily"]["temperature_2m_min"][i] | 0.0f;
    w.dayPop[i] = d["daily"]["precipitation_probability_max"][i] | 0;
  }
  w.rainT0 = d["minutely_15"]["time"][0] | 0L;
  w.rainN = 0;
  for (JsonVariant v : d["minutely_15"]["precipitation"].as<JsonArray>()) {
    if (w.rainN >= 96) break;
    float mm = v | 0.0f;
    w.rain[w.rainN++] = (uint8_t)constrain(lroundf(mm * 10), 0L, 255L);
  }
  w.has = true; w.okMs = millis(); w.err = "";
  Lock l;
  wx = w;
  return true;
}

bool fetchQuote(int i) {
  Quote &q = quotes[i];
  WiFiClientSecure c;
  c.setInsecure();
  HTTPClient h;
  h.useHTTP10(true);
  h.setTimeout(10000);
  h.setUserAgent("Mozilla/5.0 (JADE)");
  String url = String("https://query1.finance.yahoo.com/v8/finance/chart/") + q.symbol + "?range=1d&interval=15m";
  if (!h.begin(c, url)) return fail(q, "Adresse ungültig");
  int code = h.GET();
  if (code != 200) { h.end(); return fail(q, "HTTP " + String(code)); }
  JsonDocument f;
  f["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
  f["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;
  f["chart"]["result"][0]["indicators"]["quote"][0]["close"] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream(), DeserializationOption::Filter(f));
  h.end();
  JsonVariant r = d["chart"]["result"][0];
  double p = r["meta"]["regularMarketPrice"] | 0.0, prev = r["meta"]["chartPreviousClose"] | 0.0;
  if (e || p <= 0 || prev <= 0) return fail(q, "Antwort unlesbar");
  float tmp[100]; int n = 0;
  for (JsonVariant v : r["indicators"]["quote"][0]["close"].as<JsonArray>()) { if (!v.isNull() && n < 100) tmp[n++] = v.as<float>(); }
  int start = n > 40 ? n - 40 : 0;
  Lock l;
  q.n = 0;
  for (int k = start; k < n; k++) q.pts[q.n++] = tmp[k];
  q.price = p; q.prev = prev; q.has = true; q.okMs = millis(); q.err = "";
  return true;
}

long daysFromCivil(int Y, int M, int D) {  // H. Hinnant
  Y -= M <= 2;
  long era = (Y >= 0 ? Y : Y - 399) / 400;
  long yoe = Y - era * 400, doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1;
  long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

time_t parseIsoUtc(const char *s) {
  int Y, M, D, h, m, sec = 0;
  if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &sec) < 5) return 0;
  return (time_t)daysFromCivil(Y, M, D) * 86400 + h * 3600 + m * 60 + sec;
}

long today() {
  time_t t = time(nullptr);
  struct tm l;
  localtime_r(&t, &l);
  return daysFromCivil(l.tm_year + 1900, l.tm_mon + 1, l.tm_mday);
}

// Collection calendar of the Abfallwirtschaftsbetriebe Köln; this and the next two months.
bool fetchWaste() {
  if (!clockValid()) return fail(waste, "Uhrzeit fehlt");
  String st, no, add;
  { Lock l; st = cfg.wStreet; no = cfg.wNo; add = cfg.wAdd; }
  time_t t = time(nullptr);
  struct tm l;
  localtime_r(&t, &l);
  int y0 = l.tm_year + 1900, m0 = l.tm_mon + 1, m1 = (m0 + 1) % 12 + 1, y1 = m1 < m0 ? y0 + 1 : y0;
  WiFiClient c;
  HTTPClient h;
  h.setTimeout(8000);
  h.useHTTP10(true);
  String url = "http://www.awbkoeln.de/api/calendar?building_number=" + urlEncode(no) + "&building_number_addition=" + urlEncode(add) +
               "&street_code=" + urlEncode(st) + "&start_year=" + y0 + "&end_year=" + y1 + "&start_month=" + m0 + "&end_month=" + m1 + "&form=json";
  if (!h.begin(c, url)) return fail(waste, "Adresse ungültig");
  int code = h.GET();
  if (code != 200) { h.end(); return fail(waste, "HTTP " + String(code)); }
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream());
  h.end();
  if (e || !d["data"].is<JsonArray>()) return fail(waste, "Antwort unlesbar");
  long now = today();
  WasteData w;
  for (JsonObject o : d["data"].as<JsonArray>()) {
    long day = daysFromCivil(o["year"] | 0, o["month"] | 0, o["day"] | 0);
    if (day < now) continue;
    for (int k = 0; k < WASTE_N; k++) {
      if (strcmp(o["type"] | "", WASTE_TYPE[k])) continue;
      long *n = w.day[k];
      if (!n[0] || day < n[0]) { n[1] = n[0]; n[0] = day; }
      else if (day != n[0] && (!n[1] || day < n[1])) n[1] = day;
    }
  }
  w.has = true; w.okMs = millis(); w.err = "";
  Lock lk;
  waste = w;
  return true;
}

long nextCollection(int k) {
  long now = today();
  for (int i = 0; i < 2; i++) if (waste.day[k][i] >= now) return waste.day[k][i];
  return 0;
}

String collectionText(long day) {  // "Heute", "Morgen" or "Fr 4.12."
  if (!day) return "-";
  long diff = day - today();
  if (diff == 0) return "Heute";
  if (diff == 1) return "Morgen";
  time_t t = (time_t)day * 86400 + 12 * 3600;
  struct tm g;
  gmtime_r(&t, &g);
  return String(WDAY[g.tm_wday]) + " " + g.tm_mday + "." + (g.tm_mon + 1) + ".";
}

// Live departures from Transitous (MOTIS). The stop id is a single platform, which fixes the direction.
bool fetchDepartures(int i) {
  Stop s;
  { Lock l; if (i >= cfg.nStops) return false; s = cfg.stops[i]; }
  WiFiClientSecure c;
  c.setInsecure();
  HTTPClient h;
  h.useHTTP10(true);
  h.setTimeout(10000);
  h.setUserAgent("JADE/2 (+https://github.com/AndiCologne/JADE)");
  String url = "https://api.transitous.org/api/v1/stoptimes?stopId=" + urlEncode(s.id) + "&n=10&radius=0&exactRadius=true";
  if (!h.begin(c, url)) return fail(deps[i], "Adresse ungültig");
  int code = h.GET();
  if (code != 200) { h.end(); return fail(deps[i], "HTTP " + String(code)); }
  JsonDocument f;
  f["stopTimes"][0]["place"]["departure"] = true;
  f["stopTimes"][0]["routeShortName"] = true;
  f["stopTimes"][0]["cancelled"] = true;
  f["stopTimes"][0]["tripCancelled"] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream(), DeserializationOption::Filter(f));
  h.end();
  if (e || !d["stopTimes"].is<JsonArray>()) return fail(deps[i], "Antwort unlesbar");
  Departures D;
  for (JsonObject st : d["stopTimes"].as<JsonArray>()) {
    if (st["cancelled"] | false || st["tripCancelled"] | false) continue;
    if (s.line.length() && !s.line.equalsIgnoreCase(st["routeShortName"] | "")) continue;
    time_t t = parseIsoUtc(st["place"]["departure"] | "");
    if (!t) continue;
    int k = D.n < 4 ? D.n++ : 4;
    while (k > 0 && D.t[k - 1] > t) { if (k < 4) D.t[k] = D.t[k - 1]; k--; }
    if (k < 4) D.t[k] = t;
  }
  D.has = true; D.okMs = millis(); D.err = "";
  Lock l;
  deps[i] = D;
  return true;
}

// next n departure clock times of stop i
int depTimes(int i, time_t *out, int max) {
  if (!deps[i].has || !clockValid()) return 0;
  time_t now = time(nullptr);
  int n = 0;
  for (int k = 0; k < deps[i].n && n < max; k++)
    if (deps[i].t[k] >= now - 30) out[n++] = deps[i].t[k];
  return n;
}

String depText(int i, const char *sep = "  ") {
  time_t t[2];
  int n = depTimes(i, t, 2);
  if (!n) return "-";
  return n == 1 ? hhmm(t[0]) : hhmm(t[0]) + sep + hhmm(t[1]);
}

// ---------------- formatting ----------------
String fmtNum(double v, int dec, bool thousands) {
  char buf[24];
  dtostrf(fabs(v), 0, dec, buf);
  String s(buf), out;
  int dot = s.indexOf('.');
  String ip = dot < 0 ? s : s.substring(0, dot), fp = dot < 0 ? "" : s.substring(dot + 1);
  for (unsigned i = 0; i < ip.length(); i++) {
    out += ip[i];
    int rem = ip.length() - 1 - i;
    if (thousands && rem > 0 && rem % 3 == 0) out += '.';
  }
  if (dec > 0) out += "," + fp;
  bool zero = true;
  for (char ch : out) if (ch >= '1' && ch <= '9') zero = false;
  if (v < 0 && !zero) out = "-" + out;
  return out;
}

String deg(float v) { return String(lroundf(v)) + "°"; }
String duration(long secs) {  // h:mm, rounded up to the minute
  long m = (secs + 59) / 60;
  char b[12]; snprintf(b, sizeof b, "%ld:%02ld", m / 60, m % 60);
  return b;
}
double pct(const Quote &q) { return (q.price - q.prev) / q.prev * 100.0; }
String pctText(double p) { String s = fmtNum(p, 2, false); if (s[0] != '-') s = "+" + s; return s + " %"; }

const char *weatherText(int c) {
  if (c == 0) return "Klar";
  if (c == 1) return "Meist klar";
  if (c == 2) return "Teils bewölkt";
  if (c == 3) return "Bedeckt";
  if (c == 45 || c == 48) return "Nebel";
  if (c >= 51 && c <= 57) return "Nieselregen";
  if (c >= 61 && c <= 67) return "Regen";
  if (c >= 71 && c <= 77) return "Schnee";
  if (c >= 80 && c <= 82) return "Schauer";
  if (c == 85 || c == 86) return "Schneeschauer";
  if (c >= 95) return "Gewitter";
  return "";
}

// rain state: -1 no data, 0 dry for the forecast window, 1 rain starts at `at`, 2 raining (ends at `at`, or at = 0)
int rainState(time_t &at) {
  at = 0;
  if (!wx.has || wx.rainN == 0 || !clockValid()) return -1;
  time_t now = time(nullptr);
  long c = (now - wx.rainT0) / 900;
  if (c < 0) c = 0;
  if (c >= wx.rainN) return -1;
  if (wx.rain[c] >= 1) {
    for (int i = c + 1; i < wx.rainN; i++) if (wx.rain[i] == 0) { at = wx.rainT0 + i * 900L; return 2; }
    return 2;
  }
  for (int i = c + 1; i < wx.rainN; i++) if (wx.rain[i] >= 1) { at = wx.rainT0 + i * 900L; return 1; }
  return 0;
}

// "Heute 04:46", "Gestern 22:10", "Fr 27.11."
String whenText(time_t t) {
  struct tm l;
  localtime_r(&t, &l);
  long d = daysFromCivil(l.tm_year + 1900, l.tm_mon + 1, l.tm_mday), diff = today() - d;
  if (diff == 0) return "Heute " + hhmm(t);
  if (diff == 1) return "Gestern " + hhmm(t);
  return String(WDAY[l.tm_wday]) + " " + l.tm_mday + "." + (l.tm_mon + 1) + ".";
}

String spanText(long secs) {  // "3:48 Std." or "2 Tagen"
  if (secs < 86400) return duration(secs) + " Std.";
  long d = secs / 86400;
  return String(d) + (d == 1 ? " Tag" : " Tagen");
}

int isoWeek(const struct tm &t) {
  auto len = [](int y) { return (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365; };
  int y = t.tm_year + 1900, thu = t.tm_yday - (t.tm_wday + 6) % 7 + 3;
  if (thu < 0) thu += len(y - 1);
  else if (thu >= len(y)) thu -= len(y);
  return thu / 7 + 1;
}

// Sunrise and sunset for a local date (days since 1970); about a minute off at most. False on polar day or night.
bool sunTimes(long day, float lat, float lon, time_t &rise, time_t &set) {
  const double R = PI / 180;
  double j = day - 10957 + 0.0008 - lon / 360.0;
  double m = fmod(357.5291 + 0.98560028 * j, 360) * R;
  double c = 1.9148 * sin(m) + 0.02 * sin(2 * m) + 0.0003 * sin(3 * m);
  double l = fmod(m / R + c + 180 + 102.9372, 360) * R;
  double transit = j + 0.0053 * sin(m) - 0.0069 * sin(2 * l);
  double dec = asin(sin(l) * sin(23.4397 * R)), ph = lat * R;
  double cw = (sin(-0.833 * R) - sin(ph) * sin(dec)) / (cos(ph) * cos(dec));
  if (cw < -1 || cw > 1) return false;
  double w = acos(cw) / R / 360;
  rise = (time_t)llround((transit - w + 10957.5) * 86400);
  set = (time_t)llround((transit + w + 10957.5) * 86400);
  return true;
}

// ---------------- speech texts for "Vorlesen" ----------------
String sayTime(time_t t) { return hhmm(t) + " Uhr"; }
String sayDur(long secs) {  // "1 Stunde und 15 Minuten"
  long m = (secs + 59) / 60, h = m / 60;
  m %= 60;
  String s;
  if (h) s = String(h) + (h == 1 ? " Stunde" : " Stunden");
  if (m) s += (h ? " und " : "") + String(m) + (m == 1 ? " Minute" : " Minuten");
  return s.length() ? s : String("weniger als einer Minute");
}
String sayDeg(float v) { long d = lroundf(v); return String(d) + (abs(d) == 1 ? " Grad" : " Grad"); }
String sayDay(long day) {
  long diff = day - today();
  if (diff == 0) return "heute";
  if (diff == 1) return "morgen";
  time_t t = (time_t)day * 86400 + 12 * 3600;
  struct tm g;
  gmtime_r(&t, &g);
  return String("am ") + WDAY_LONG[g.tm_wday] + ", den " + g.tm_mday + ". " + MONTH[g.tm_mon];
}

String speechText(int p) {
  Lock l;
  time_t now = time(nullptr);
  struct tm lt;
  localtime_r(&now, &lt);
  switch (p) {
    case P_CLOCK:
      if (!clockValid()) return "Die Uhrzeit wird noch geladen.";
      return "Es ist " + sayTime(now) + ". Heute ist " + WDAY_LONG[lt.tm_wday] + ", der " + lt.tm_mday + ". " + MONTH[lt.tm_mon] + " " +
             (lt.tm_year + 1900) + ", Kalenderwoche " + isoWeek(lt) + ".";
    case P_DSL:
      if (!dsl.has) return "Die Werte der DSL-Leitung fehlen noch.";
      return "Die DSL-Leitung schafft " + fmtNum(dsl.down, 1, false) + " Megabit pro Sekunde im Download und " + fmtNum(dsl.up, 1, false) +
             " Megabit pro Sekunde im Upload.";
    case P_NET: {
      if (!net.has) return "Der Zustand der Internetverbindung wird noch ermittelt.";
      if (!net.online) return "Das Internet ist nicht erreichbar" + (net.since ? ", seit " + sayTime(net.since) : String("")) + ".";
      String s = "Die Internetverbindung steht.";
      if (net.ms >= 0) s += " Die Antwortzeit beträgt " + String(net.ms) + " Millisekunden.";
      if (clockValid() && net.since) {
        long up = now - net.since;
        s += up < 86400 ? " Online seit " + sayDur(up) + "." : " Online seit " + String(up / 86400) + (up < 172800 ? " Tag." : " Tagen.");
      }
      return s;
    }
    case P_NOW:
      if (!wx.has) return "Die Wetterdaten werden noch geladen.";
      return "In " + cfg.place + " sind es jetzt " + sayDeg(wx.temp) + ", " + weatherText(wx.code) + ". Heute höchstens " +
             String(lroundf(wx.dayHi[0])) + " und mindestens " + sayDeg(wx.dayLo[0]) + ".";
    case P_DAYS: {
      if (!wx.has) return "Die Vorhersage wird noch geladen.";
      String s = "Die Vorhersage für " + cfg.place + ". ";
      for (int i = 0; i < 3; i++) {
        struct tm d;
        localtime_r(&wx.dayT[i], &d);
        s += (i == 0 ? String("Heute") : String(WDAY_LONG[d.tm_wday])) + ": " + weatherText(wx.dayCode[i]) + ", " + String(lroundf(wx.dayHi[i])) +
             " bis " + sayDeg(wx.dayLo[i]);
        if (wx.dayPop[i] >= 10) s += ", Regenwahrscheinlichkeit " + String(wx.dayPop[i]) + " Prozent";
        s += ". ";
      }
      return s;
    }
    case P_RAIN: {
      time_t at;
      int st = rainState(at);
      if (st < 0) return "Die Regendaten werden noch geladen.";
      if (st == 0) return "Kein Regen in den nächsten 24 Stunden.";
      if (st == 1) return "Regen erwartet in " + sayDur(at - now) + ", gegen " + sayTime(at) + ".";
      if (at == 0) return "Es regnet, und ein Ende ist in den nächsten 24 Stunden nicht in Sicht.";
      return "Es regnet. Der Regen hört in " + sayDur(at - now) + " auf, gegen " + sayTime(at) + ".";
    }
    case P_SUN: {
      time_t rise, set;
      if (!clockValid() || !sunTimes(today(), cfg.lat, cfg.lon, rise, set)) return "Die Sonnenzeiten sind gerade nicht verfügbar.";
      if (now > set) {
        sunTimes(today() + 1, cfg.lat, cfg.lon, rise, set);
        return "Die Sonne ist untergegangen. Morgen geht sie um " + sayTime(rise) + " auf und um " + sayTime(set) + " unter.";
      }
      String s = "Die Sonne geht heute um " + sayTime(rise) + " auf und um " + sayTime(set) + " unter.";
      if (now >= rise) s += " Es bleibt noch " + sayDur(set - now) + " hell.";
      return s;
    }
    case P_DEP: {
      if (cfg.nStops == 0) return "Es ist keine Haltestelle eingerichtet.";
      String s = "Die nächsten Abfahrten. ";
      for (int i = 0; i < cfg.nStops; i++) {
        time_t t[2];
        int n = depTimes(i, t, 2);
        const Stop &st = cfg.stops[i];
        s += (st.line.length() ? "Linie " + st.line : String("")) + " ab " + st.name + ": ";
        if (!n) s += "keine Abfahrt bekannt. ";
        else if (n == 1) s += "um " + sayTime(t[0]) + ". ";
        else s += "um " + sayTime(t[0]) + " und um " + sayTime(t[1]) + ". ";
      }
      return s;
    }
    case P_WASTE: {
      if (!cfg.wStreet.length()) return "Es ist keine Adresse für die Müllabfuhr eingerichtet.";
      if (!waste.has) return "Die Abfuhrtermine werden noch geladen.";
      String s = "Die nächsten Abfuhrtermine. ";
      for (int k = 0; k < WASTE_N; k++) {
        long d = nextCollection(k);
        s += String(WASTE_NAME[k]) + ": " + (d ? sayDay(d) : String("kein Termin bekannt")) + ". ";
      }
      return s;
    }
    case P_NEWS1: case P_NEWS2: case P_NEWS3: {
      int k = p - P_NEWS1;
      if (!news.has || k >= news.n) return "Die Nachrichten werden noch geladen.";
      String t = "Nachricht " + String(k + 1) + (news.time[k].length() ? ", von " + news.time[k] + " Uhr" : String("")) + ". " + news.title[k];
      if (p == detailPage && news.text[k].length()) t += ". " + news.text[k];
      return t;
    }
    case P_BREAK:
      if (!brk.active) return "Zurzeit gibt es keine Eilmeldung.";
      return "Eilmeldung" + (brk.time.length() ? " von " + brk.time + " Uhr" : String("")) + ". " + brk.title + ". " + brk.text;
    case P_DAX: case P_NDQ: {
      const Quote &q = quotes[p - P_DAX];
      if (!q.has) return String(q.spoken) + " wird noch geladen.";
      double c = pct(q);
      return String(q.spoken) + " steht bei " + fmtNum(q.price, 0, true) + " Punkten, " + (c >= 0 ? "plus " : "minus ") + fmtNum(fabs(c), 2, false) +
             " Prozent gegenüber dem Vortag.";
    }
    case P_QR:
      return "Die Einstellungen öffnest du im Browser unter " + String(HOSTNAME) + " Punkt local, oder mit der Adresse " + WiFi.localIP().toString() +
             ". Oder scanne einfach den QR-Code mit dem Handy.";
  }
  return "";
}

// ---------------- speech output ----------------
volatile int ttsState = 0;        // 0 idle, 1 loading, 2 playing
volatile unsigned long ttsEndAt = 0;  // when the speaker last fell silent (the microphone ignores its echo)
volatile bool ttsStop = false;
String ttsText, ttsUrl, ttsVoice;
String toastText;
unsigned long toastUntil = 0;
bool redrawNow = false;
void toast(const String &t) { toastText = t; toastUntil = millis() + 3000; redrawNow = true; }

volatile bool ttsAlert = false;  // play the warning tone before the text

// Rising two-tone warning (880 / 660 Hz, 0.3 s each), swelling from quiet to the set volume within 4 seconds; red LED flashes along.
void playAlert() {
  const int SR = EXAMPLE_SAMPLE_RATE, BLK = 512;
  const float NOTE = 0.3f, TOTAL = 16 * NOTE;
  int vol = max(40, (int)cfg.vol);  // a warning must be audible even with quiet speech
  float peak = 25000.0f * vol * vol / 10000.0f;
  int16_t out[BLK];
  double ph = 0;
  digitalWrite(AMP_EN, LOW);
  size_t total = (size_t)(TOTAL * SR);
  for (size_t i = 0; i < total && !ttsStop; i += BLK) {
    float t0 = (float)i / SR, env = 0.08f + 0.92f * powf(min(1.0f, t0 / 4.0f), 1.6f);
    bool high = (int)(t0 / NOTE) % 2 == 0;
    for (int j = 0; j < BLK; j++) {
      float t = (float)(i + j) / SR, in = fmodf(t, NOTE);
      float f = (int)(t / NOTE) % 2 == 0 ? 880.0f : 660.0f;
      float edge = min(1.0f, min(in, NOTE - in) / 0.012f);  // soft note edges, no clicks
      ph += 2 * PI * f / SR;
      if (ph > 2 * PI) ph -= 2 * PI;
      float v = (sinf(ph) + 0.3f * sinf(2 * ph) + 0.12f * sinf(3 * ph)) / 1.42f;
      out[j] = i + j < total ? (int16_t)(v * peak * env * edge) : 0;
    }
    rgbLedWrite(LED_PIN, (int)(env * (high ? 140 : 40)), 0, 0);
    i2s.write((uint8_t *)out, sizeof out);
  }
  rgbLedWrite(LED_PIN, 0, 0, 0);
  memset(out, 0, sizeof out);
  for (int z = 0; z < 8; z++) i2s.write((uint8_t *)out, sizeof out);
  digitalWrite(AMP_EN, HIGH);
}

void ttsRun(void *) {
  uint8_t *buf = nullptr;
  size_t len = 0;
  String err;
  if (ttsAlert) {
    ttsState = 2;
    redrawNow = true;
    playAlert();
    ttsAlert = false;
    if (ttsText.length() && !ttsStop) { ttsState = 1; redrawNow = true; delay(400); }
  }
  if (ttsText.length() && !ttsStop) {
    WiFiClient c;
    HTTPClient h;
    h.setTimeout(20000);
    h.useHTTP10(true);
    if (!h.begin(c, ttsUrl + "/tts?voice=" + urlEncode(ttsVoice) + "&text=" + urlEncode(ttsText))) err = "Adresse ungültig";
    else {
      int code = h.GET();
      int size = h.getSize();
      if (code != 200) err = code < 0 ? "Sprachdienst nicht erreichbar" : "Sprachdienst: Fehler " + String(code);
      else if (size <= 44 || size > 6000000) err = "Ungültige Antwort";
      else if (!(buf = (uint8_t *)ps_malloc(size))) err = "Zu wenig Speicher";
      else {
        auto *st = h.getStreamPtr();
        unsigned long last = millis();
        while ((int)len < size && !ttsStop && millis() - last < 8000) {
          int a = st->available();
          if (a <= 0) { delay(2); continue; }
          len += st->read(buf + len, min(a, size - (int)len));
          last = millis();
        }
        if ((int)len < size && !ttsStop) err = "Übertragung abgebrochen";
      }
      h.end();
    }
  }
  if (err.length()) toast(err);
  if (buf && !err.length() && !ttsStop) {
    // find the "data" chunk of the RIFF/WAVE file (44.1 kHz, 16 bit, mono from the speech service)
    size_t pos = 12, dataAt = 0, dataLen = 0;
    while (pos + 8 <= len) {
      uint32_t sz = buf[pos + 4] | buf[pos + 5] << 8 | buf[pos + 6] << 16 | (uint32_t)buf[pos + 7] << 24;
      if (!memcmp(buf + pos, "data", 4)) { dataAt = pos + 8; dataLen = min((size_t)sz, len - dataAt); break; }
      pos += 8 + sz + (sz & 1);
    }
    if (dataAt) {
      ttsState = 2;
      redrawNow = true;
      int vol = cfg.vol;
      digitalWrite(AMP_EN, LOW);
      int16_t *s = (int16_t *)(buf + dataAt);
      size_t n = dataLen / 2;
      int32_t gain = vol * vol * 256 / 10000;  // perceived loudness is roughly quadratic
      const size_t BLK = 512;
      int16_t out[BLK];
      float env = 0;  // LED on the back glows blue and follows the loudness of the voice
      int lastLed = -1;
      for (size_t i = 0; i < n && !ttsStop; i += BLK) {
        size_t k = min(BLK, n - i);
        int64_t sq = 0;
        for (size_t j = 0; j < k; j++) { out[j] = (int16_t)constrain((s[i + j] * gain) >> 8, -32768, 32767); sq += (int32_t)s[i + j] * s[i + j]; }
        float lvl = min(1.0f, sqrtf((float)sq / k) / 6000.0f);  // speech RMS, independent of the volume setting
        env = lvl > env ? env + (lvl - env) * 0.6f : env + (lvl - env) * 0.12f;  // fast rise, slow fall
        int v = 6 + (int)(env * 90);
        if (v != lastLed) { rgbLedWrite(LED_PIN, v / 25, v / 2, v); lastLed = v; }
        i2s.write((uint8_t *)out, k * 2);
      }
      rgbLedWrite(LED_PIN, 0, 0, 0);
      memset(out, 0, sizeof out);
      for (int z = 0; z < 8; z++) i2s.write((uint8_t *)out, sizeof out);  // flush the DMA buffers with silence
      digitalWrite(AMP_EN, HIGH);
    } else toast("Ungültige Antwort");
  }
  free(buf);
  ttsEndAt = millis();
  ttsState = 0;
  redrawNow = true;
  vTaskDelete(nullptr);
}

void speak(const String &text) {
  if (ttsState) { ttsStop = true; return; }  // second tap stops
  if (!cfg.tts.length()) { toast("Kein Sprachdienst eingerichtet"); return; }
  if (WiFi.status() != WL_CONNECTED) { toast("Kein WLAN"); return; }
  ttsText = text; ttsUrl = cfg.tts; ttsVoice = cfg.voice;
  while (ttsUrl.endsWith("/")) ttsUrl.remove(ttsUrl.length() - 1);
  if (!ttsUrl.startsWith("http")) ttsUrl = "http://" + ttsUrl;
  ttsStop = false;
  ttsState = 1;
  redrawNow = true;
  xTaskCreatePinnedToCore(ttsRun, "tts", 8192, nullptr, 3, nullptr, 1);
}

void alertAndSpeak(const String &text) {  // warning tone, then the text if there is one and a speech service
  if (ttsState) return;
  bool say = text.length() && cfg.tts.length() && WiFi.status() == WL_CONNECTED;
  ttsText = say ? text : String(""); ttsUrl = cfg.tts; ttsVoice = cfg.voice;
  while (ttsUrl.endsWith("/")) ttsUrl.remove(ttsUrl.length() - 1);
  if (!ttsUrl.startsWith("http")) ttsUrl = "http://" + ttsUrl;
  ttsStop = false;
  ttsAlert = true;
  ttsState = 2;
  redrawNow = true;
  xTaskCreatePinnedToCore(ttsRun, "tts", 8192, nullptr, 3, nullptr, 1);
}

void stopSpeech() { if (ttsState) ttsStop = true; }

// ---------------- microphone: a noise wakes the display from standby ----------------
volatile float micMax = -96;           // loudest block since the web interface last asked, dB full scale
volatile unsigned long micLoudAt = 0;  // last time a noise crossed the wake threshold
float micThreshold() { return -16.0f - 5.0f * cfg.sens; }  // sensitivity 1 = loud noises only (-21 dB) .. 10 = very quiet (-66 dB); a quiet room is about -74 dB

void micTask(void *) {
  static int16_t s[1024];  // about 23 ms
  for (;;) {
    size_t n = i2s.readBytes((char *)s, sizeof s) / 2;
    if (!n) { delay(20); continue; }
    int64_t sum = 0, sq = 0;
    for (size_t i = 0; i < n; i++) { sum += s[i]; sq += (int32_t)s[i] * s[i]; }
    float mean = (float)sum / n, var = (float)sq / n - mean * mean;  // without the DC offset
    float db = 20 * log10f(sqrtf(max(var, 1.0f)) / 32768.0f);
    if (db > micMax) micMax = db;
    bool echo = ttsState || millis() - ttsEndAt < 1500;  // our own voice must not wake the display
    if (!echo && cfg.sens && db > micThreshold()) micLoudAt = millis();
  }
}

// ---------------- drawing helpers ----------------
int sc(float v, float s) { return (int)lroundf(v * s); }

void txt(const String &s, int x, int y, const lgfx::IFont *f, uint32_t col, textdatum_t d = textdatum_t::baseline_left) {
  G->setFont(f);
  G->setTextColor(col);
  G->setTextDatum(d);
  G->drawString(s.c_str(), x, y);
}
void txtC(const String &s, int cx, int y, const lgfx::IFont *f, uint32_t col) { txt(s, cx, y, f, col, textdatum_t::baseline_center); }
void txtR(const String &s, int rx, int y, const lgfx::IFont *f, uint32_t col) { txt(s, rx, y, f, col, textdatum_t::baseline_right); }
int tw(const String &s, const lgfx::IFont *f) { G->setFont(f); return G->textWidth(s.c_str()); }

void header(const String &title) {
  txt(title, 14, 28, &fB17, C_LBL);
  txtR(clockValid() ? hhmm(time(nullptr)) : String("--:--"), 306, 28, &fR17, C_SEC);
}

void noData(const String &err) {
  txtC("Keine Daten", 160, 112, &fB20, C_LBL);
  txtC(err.length() ? err : String("wird geladen ..."), 160, 142, &fR14, C_SEC);
}

void ring(int x, int y, int r, int t, uint32_t col) {  // degree sign etc.
  G->fillSmoothCircle(x, y, r, col);
  G->fillSmoothCircle(x, y, r - t, C_BG);
}

// SF-Symbols-like weather glyphs, base grid 16 x 16, scaled by s
void cloud(int x, int y, float s, int pad, uint32_t col) {
  G->fillSmoothCircle(x + sc(4, s), y + sc(7, s), sc(3, s) + pad, col);
  G->fillSmoothCircle(x + sc(8.5, s), y + sc(4.5, s), sc(4.5, s) + pad, col);
  G->fillSmoothCircle(x + sc(12, s), y + sc(7, s), sc(3, s) + pad, col);
  G->fillRect(x + sc(4, s), y + sc(7, s) - pad, sc(8, s) + 1, sc(3, s) + 1 + 2 * pad, col);
}

void sun(int cx, int cy, float s) {
  int r = sc(2.6, s);
  G->fillSmoothCircle(cx, cy, r, C_YELLOW);
  for (int k = 0; k < 8; k++) {
    float a = k * PI / 4, c = cosf(a), n = sinf(a);
    float r1 = r + 1.6f * s, r2 = r1 + 1.8f * s;
    G->drawWideLine(cx + lroundf(c * r1), cy + lroundf(n * r1), cx + lroundf(c * r2), cy + lroundf(n * r2), max(0.8f, 0.35f * s), C_YELLOW);
  }
}

void moon(int cx, int cy, float s) {
  int r = sc(4.5, s);
  G->fillSmoothCircle(cx, cy, r, C_MOON);
  G->fillSmoothCircle(cx + sc(2.5, s), cy - sc(2, s), r, C_BG);
}

void weatherIcon(int x, int y, float s, int code, bool day) {
  bool precip = (code >= 51 && code <= 67) || (code >= 80 && code <= 82);
  bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
  bool storm = code >= 95, fog = code == 45 || code == 48;
  if (code <= 1) {
    if (day) sun(x + sc(8, s), y + sc(8, s), s); else moon(x + sc(8, s), y + sc(8, s), s);
    return;
  }
  if (code == 2) {  // sun behind cloud
    if (day) sun(x + sc(5.5, s), y + sc(5, s), s * 0.8f); else moon(x + sc(6, s), y + sc(5, s), s * 0.75f);
    cloud(x + sc(2, s), y + sc(4, s), s * 0.85f, max(2, sc(0.6, s)), C_BG);
    cloud(x + sc(2, s), y + sc(4, s), s * 0.85f, 0, C_CLOUD);
    return;
  }
  if (code == 3) { cloud(x, y + sc(3, s), s, 0, C_CLOUD); return; }
  cloud(x, y, s, 0, C_CLOUD);
  int y0 = y + sc(12, s), y1 = y + sc(15.5, s);
  float lw = max(1.0f, 0.45f * s);
  if (fog) {
    G->drawWideLine(x + sc(2, s), y0, x + sc(14, s), y0, lw, C_SEC);
    G->drawWideLine(x + sc(4, s), y1, x + sc(14, s), y1, lw, C_SEC);
  } else if (snow) {
    for (int i = 0; i < 3; i++) G->fillSmoothCircle(x + sc(4 + 4 * i, s), y + sc(i % 2 ? 14.5 : 13, s), max(1, sc(0.9, s)), C_LBL);
  } else if (storm) {
    int bx = x + sc(8, s);
    G->fillTriangle(bx + sc(1, s), y + sc(10, s), bx - sc(2.5, s), y + sc(14, s), bx + sc(0.5, s), y + sc(14, s), C_YELLOW);
    G->fillTriangle(bx + sc(1.5, s), y + sc(13, s), bx - sc(0.5, s), y + sc(13, s), bx - sc(1.5, s), y + sc(17, s), C_YELLOW);
  } else if (precip) {
    for (int i = 0; i < 3; i++) {
      int lx = x + sc(4.5 + 4 * i, s);
      G->drawWideLine(lx, y0, lx - sc(1.5, s), y1, lw, C_BLUE);
    }
  }
}

void arrowGlyph(int x, int base, bool up, uint32_t col) {  // 26 x 32 px arrow
  int top = base - 32;
  if (up) { G->fillTriangle(x, top + 14, x + 26, top + 14, x + 13, top, col); G->fillRect(x + 9, top + 13, 9, 19, col); }
  else { G->fillTriangle(x, base - 14, x + 26, base - 14, x + 13, base, col); G->fillRect(x + 9, top, 9, 19, col); }
}

void drop(int x, int y, uint32_t col) {  // 10 x 14 px raindrop
  G->fillTriangle(x + 5, y, x, y + 8, x + 10, y + 8, col);
  G->fillSmoothCircle(x + 5, y + 9, 5, col);
}

// ---------------- pages ----------------
void rateRow(int base, bool up, float mbit) {
  arrowGlyph(14, base, up, up ? C_GREEN : C_BLUE);
  String v = fmtNum(mbit, 1, false);
  txt(v, 54, base, &fB42, C_LBL);
  txt("Mbit/s", 54 + tw(v, &fB42) + 10, base, &fR17, C_SEC);
}

void pageDsl() {
  header("DSL-Leitung");
  if (!dsl.has) return noData(dsl.err);
  rateRow(105, false, dsl.down);
  rateRow(178, true, dsl.up);
}

void bigTemp(float t, int x, int base) {
  String v = String(lroundf(t));
  txt(v, x, base, &fN49, C_LBL);
  ring(x + tw(v, &fN49) + 10, base - 42, 7, 3, C_LBL);
}

void pageNow() {
  header(cfg.place);
  if (!wx.has) return noData(wx.err);
  bigTemp(wx.temp, 14, 112);
  weatherIcon(206, 44, 6.0f, wx.code, wx.isDay);
  txt(weatherText(wx.code), 14, 158, &fB20, C_LBL);
  txt("H " + deg(wx.dayHi[0]) + "   T " + deg(wx.dayLo[0]), 14, 190, &fR17, C_SEC);
}

void pageDays() {
  header("Vorhersage");
  if (!wx.has) return noData(wx.err);
  for (int i = 0; i < 3; i++) {
    int cx = 54 + i * 106;
    if (i) G->drawFastVLine(cx - 53, 48, 140, C_CELL2);
    struct tm d;
    localtime_r(&wx.dayT[i], &d);
    txtC(i == 0 ? String("Heute") : String(WDAY_LONG[d.tm_wday]).substring(0, 2), cx, 64, &fB17, C_LBL);
    weatherIcon(cx - 26, 76, 3.25f, wx.dayCode[i], true);
    String hi = deg(wx.dayHi[i]), lo = deg(wx.dayLo[i]);
    int wh = tw(hi, &fB20), wl = tw(lo, &fR20), x = cx - (wh + 8 + wl) / 2;
    txt(hi, x, 160, &fB20, C_LBL);
    txt(lo, x + wh + 8, 160, &fR20, C_SEC);
    if (wx.dayPop[i] >= 10) {
      String p = String(wx.dayPop[i]) + " %";
      int w = tw(p, &fR14), px = cx - (w + 16) / 2;
      drop(px, 174, C_BLUE);
      txt(p, px + 16, 189, &fR14, C_BLUE);
    }
  }
}

// precipitation of the next 6 hours as bars (15 min each)
void rainBars(int x0, int y1, int w, int h) {
  if (!wx.has || !clockValid()) return;
  long c = max(0L, (long)((time(nullptr) - wx.rainT0) / 900));
  const int N = 24;
  int bw = w / N;
  for (int i = 0; i < N && c + i < wx.rainN; i++) {
    int v = wx.rain[c + i];
    int bh = v ? max(3, min(h, v * h / 30)) : 1;  // 3 mm per 15 min fills the chart
    G->fillRect(x0 + i * bw, y1 - bh, bw - 2, bh, v ? C_BLUE : C_TER);
  }
  txt("jetzt", x0, y1 + 14, &fR11, C_SEC);
  txtR("+6 Std.", x0 + w - 2, y1 + 14, &fR11, C_SEC);
}

void pageRain() {
  header("Regen");
  time_t at;
  int st = rainState(at);
  if (st < 0) return noData(wx.err);
  if (st == 0) {
    txt("Trocken", 14, 90, &fB35, C_LBL);
    txt("Kein Regen in den", 14, 128, &fR17, C_SEC);
    txt("nächsten 24 Stunden", 14, 152, &fR17, C_SEC);
    weatherIcon(222, 44, 5.0f, wx.code <= 2 ? wx.code : 3, wx.isDay);
    return;
  }
  if (st == 2 && at == 0) {
    txt("Es regnet", 14, 90, &fB35, C_LBL);
    txt("Kein Ende in den", 14, 128, &fR17, C_SEC);
    txt("nächsten 24 Stunden", 14, 152, &fR17, C_SEC);
    weatherIcon(222, 44, 5.0f, 61, true);
    return;
  }
  txt(st == 1 ? "Regen erwartet in" : "Regen hört auf in", 14, 62, &fR17, C_SEC);
  String d = duration(at - time(nullptr));
  txt(d, 14, 112, &fB42, C_LBL);
  txt("Std.", 14 + tw(d, &fB42) + 8, 112, &fR17, C_SEC);
  txt("ca. " + hhmm(at) + " Uhr", 14, 144, &fR17, C_LBL);
  weatherIcon(236, 48, 4.2f, st == 1 ? 61 : 2, true);
  rainBars(14, 184, 292, 24);
}

void pageDep() {
  if (cfg.depTitle.length()) {  // operator name as a logo badge
    int w = tw(cfg.depTitle, &fB17) + 16;
    G->fillSmoothRoundRect(14, 8, w, 28, 6, C_RED);
    txt(cfg.depTitle, 22, 29, &fB17, C_LBL);
    txtR(clockValid() ? hhmm(time(nullptr)) : String("--:--"), 306, 28, &fR17, C_SEC);
  } else header("Abfahrten");
  if (cfg.nStops == 0) {
    txtC("Keine Haltestelle", 160, 112, &fB20, C_LBL);
    txtC("in " + String(HOSTNAME) + ".local einrichten", 160, 142, &fR14, C_SEC);
    return;
  }
  bool any = false;
  for (int i = 0; i < cfg.nStops; i++) any |= deps[i].has;
  if (!any) return noData(deps[0].err);
  int gap = cfg.nStops <= 2 ? 62 : 52, top = cfg.nStops <= 2 ? 92 : 82;
  for (int i = 0; i < cfg.nStops; i++) {
    int base = top + i * gap;
    const Stop &s = cfg.stops[i];
    String ln = s.line.length() ? s.line : String("?");
    int bw = max(40, tw(ln, &fB20) + 14);
    G->fillSmoothRoundRect(14, base - 26, bw, 34, 6, C_LBL);
    txtC(ln, 14 + bw / 2, base, &fB20, C_BG);
    time_t t[2];
    int n = depTimes(i, t, 2);
    String t1 = n ? hhmm(t[0]) : String(deps[i].has ? "-" : "?"), t2 = n > 1 ? hhmm(t[1]) : String("");
    int w2 = t2.length() ? tw(t2, &fR17) + 10 : 0;
    if (w2) txtR(t2, 306, base - 1, &fR17, C_SEC);
    int w1 = tw(t1, &fB20);
    txtR(t1, 306 - w2, base, &fB20, C_LBL);
    // stop name, abbreviated with a period if it does not fit
    String nm = s.name;
    int room = 306 - w2 - w1 - 10 - (14 + bw + 8);
    const lgfx::IFont *nf = tw(nm, &fR17) <= room ? &fR17 : &fR14;  // long names: smaller font first
    if (tw(nm, nf) > room) {
      while (nm.length() > 1 && tw(nm + ".", nf) > room) {
        int cut = nm.length() - 1;
        while (cut > 0 && (nm[cut] & 0xC0) == 0x80) cut--;
        nm = nm.substring(0, cut);
        nm.trim();
      }
      if (!nm.endsWith(".")) nm += ".";
    }
    txt(nm, 14 + bw + 8, base - 1, nf, C_LBL);
  }
}

void binGlyph(int x, int base, uint32_t col) {  // 22 x 28 px waste bin
  int top = base - 28;
  G->fillRect(x + 7, top, 8, 3, col);                     // handle
  G->fillSmoothRoundRect(x, top + 3, 22, 5, 2, col);      // lid
  G->fillSmoothRoundRect(x + 2, top + 9, 18, 19, 3, col); // body
  G->fillRect(x + 7, top + 12, 2, 12, C_BG);
  G->fillRect(x + 13, top + 12, 2, 12, C_BG);
}

void pageWaste() {
  header("Müllabfuhr");
  if (!cfg.wStreet.length()) {
    txtC("Keine Adresse", 160, 112, &fB20, C_LBL);
    txtC("in " + String(HOSTNAME) + ".local einrichten", 160, 142, &fR14, C_SEC);
    return;
  }
  if (!waste.has) return noData(waste.err);
  const uint32_t BIN_COL[WASTE_N] = {0x8E8E93, C_YELLOW, C_BLUE};
  for (int k = 0; k < WASTE_N; k++) {
    int base = 86 + k * 50;
    binGlyph(14, base, BIN_COL[k]);
    txt(WASTE_NAME[k], 48, base - 4, &fR17, C_LBL);
    long day = nextCollection(k);
    String t = collectionText(day);
    int w = tw(t, &fB20);
    if (day && day - today() <= 1) {  // today / tomorrow: pill as a reminder
      G->fillSmoothRoundRect(306 - w - 20, base - 30, w + 20, 34, 17, C_ORANGE);
      txtR(t, 296, base - 5, &fB20, C_BG);
    } else txtR(t, 306, base - 4, &fB20, C_LBL);
  }
}

void labelValue(int base, const char *label, const String &value) {
  txt(label, 14, base, &fR14, C_SEC);
  txtR(value, 306, base, &fB17, C_LBL);
}

void pageNet() {
  header("Internet");
  if (!net.has) return noData(net.err);
  if (!net.online) {
    txt("Offline", 14, 100, &fB35, C_RED);
    labelValue(150, "seit", net.since ? hhmm(net.since) + " Uhr" : String("?"));
    return;
  }
  String v = net.ms >= 0 ? String(net.ms) : String("-");
  txt(v, 14, 104, &fN49, C_LBL);
  txt("ms", 14 + tw(v, &fN49) + 8, 104, &fR17, C_SEC);
  if (net.n > 1) {  // last 30 measurements (15 minutes)
    int first = net.n > 30 ? net.n - 30 : 0, y1 = 104, hgt = 54;
    uint16_t hi = 30;
    for (int i = first; i < net.n; i++) hi = max(hi, net.hist[i]);
    for (int i = first; i < net.n; i++) {
      int x = 302 - (net.n - 1 - i) * 5;
      int bh = max(2, (int)net.hist[i] * hgt / hi);
      G->fillRect(x, y1 - bh + 1, 4, bh, net.hist[i] > 80 ? C_ORANGE : C_GREEN);
    }
  }
  if (clockValid() && net.since) {
    time_t out = net.lastOut ? net.lastOut : net.since;
    labelValue(150, "Letzter Ausfall", whenText(out));
    labelValue(184, "Online seit", spanText(time(nullptr) - net.since));
  }
}

// word wrap into at most maxLines lines of width w; words may break after a hyphen.
// Returns false if the text did not fit (also when a single piece is wider than the line).
bool wrap(const String &text, int w, int maxLines, String *lines, int &count, const lgfx::IFont *f) {
  auto Wd = [&](const String &t) { return tw(t, f); };
  count = 0;
  String line;
  bool fits = true;
  int i = 0, n = text.length();
  while (i < n) {
    while (i < n && text[i] == ' ') i++;
    if (i >= n) break;
    int j = i;
    while (j < n && text[j] != ' ') j++;
    String word = text.substring(i, j);
    i = j;
    bool glue = false;  // piece continues the previous one without a space
    while (word.length()) {
      String piece = word;
      int h = word.indexOf('-');
      if (Wd(word) > w && h > 0 && h < (int)word.length() - 1) piece = word.substring(0, h + 1);
      word = word.substring(piece.length());
      if (Wd(piece) > w) fits = false;
      String t = line.length() ? line + (glue ? "" : " ") + piece : piece;
      if (Wd(t) <= w || !line.length()) line = t;
      else {
        if (count == maxLines - 1) {  // last line: cut with "..."
          while (line.length() && Wd(line + " ...") > w) {
            int sp = line.lastIndexOf(' ');
            line = sp > 0 ? line.substring(0, sp) : String("");
          }
          lines[count++] = line + " ...";
          return false;
        }
        lines[count++] = line;
        line = piece;
      }
      glue = true;
    }
  }
  if (line.length() && count < maxLines) lines[count++] = line;
  return fits;
}

void pageNews(int k) {
  txt("Welt", 14, 28, &fB17, C_LBL);
  String right = String(k + 1) + "/" + NEWS_N + (k < news.n && news.time[k].length() ? "   " + news.time[k] : String(""));
  txtR(right, 306, 28, &fR17, C_SEC);
  if (!news.has || k >= news.n) return noData(news.err);
  // the largest font in which the whole headline fits, extra height spread as line spacing, block centred
  static const lgfx::IFont *const FONTS[] = {&fB30, &fB25, &fB20, &fB17, &fB14};
  const int NF = 5, TOP = 40, BOTTOM = 198;
  String lines[8];
  int n = 0, asc = 0, lh = 0;
  for (int f = 0; f < NF; f++) {
    G->setFont(FONTS[f]);
    int fh = G->fontHeight();
    asc = fh * 3 / 4;
    lh = fh + 4;
    int maxLines = min(8, (BOTTOM - TOP + 4) / lh);
    if (maxLines < 1) continue;
    if (wrap(news.title[k], 292, maxLines, lines, n, FONTS[f]) || f == NF - 1) {
      int block = (n - 1) * lh + fh, spare = BOTTOM - TOP - block;
      if (n > 1 && spare > 0) { int add = min(spare / (n - 1), lh / 3); lh += add; spare -= add * (n - 1); }
      int y = TOP + max(0, spare / 2) + asc;
      for (int i = 0; i < n; i++, y += lh) txt(lines[i], 14, y, FONTS[f], C_LBL);
      return;
    }
  }
}

// headline (bold) and text (regular) in the largest font pair that fits between top and bottom
void fitBlock(const String &head, const String &body, const lgfx::IFont *const *hf, const lgfx::IFont *const *bf, int nf, int top, int bottom,
              uint32_t headCol) {
  String hl[6], bl[12];
  for (int f = 0; f < nf; f++) {
    // u8g2 fonts report the full glyph box (accents, descenders): 80 % of it is a comfortable line pitch
    G->setFont(hf[f]); int hh = G->fontHeight(), hlh = hh * 4 / 5 + 1;
    G->setFont(bf[f]); int bh = G->fontHeight(), blh = bh * 4 / 5;
    int nh = 0, nb = 0;
    bool ok = wrap(head, 292, 4, hl, nh, hf[f]);
    int used = nh * hlh, gap = body.length() ? 8 : 0;
    int maxB = min(12, (bottom - top - used - gap) / blh);
    if (body.length()) ok = ok && maxB > 0 && wrap(body, 292, max(1, maxB), bl, nb, bf[f]);
    if (!ok && f < nf - 1) continue;
    int total = used + (nb ? gap + nb * blh : 0);
    int y = top + max(0, (bottom - top - total) / 3);  // a little above the middle
    for (int i = 0; i < nh; i++) txt(hl[i], 14, y + hlh * 3 / 4 + i * hlh, hf[f], headCol);
    y += used + gap;
    for (int i = 0; i < nb; i++) txt(bl[i], 14, y + blh * 3 / 4 + i * blh, bf[f], C_SEC);
    return;
  }
}

void pageNewsDetail(int k) {  // after a tap on a headline: headline and teaser of the article
  txt("Welt", 14, 28, &fB17, C_LBL);
  txtR(String(k + 1) + "/" + NEWS_N + (news.time[k].length() ? "   " + news.time[k] : String("")), 306, 28, &fR17, C_SEC);
  static const lgfx::IFont *const HF[] = {&fB20, &fB17, &fB14, &fB14, &fB11};
  static const lgfx::IFont *const BF[] = {&fR17, &fR17, &fR17, &fR14, &fR11};
  String body = news.text[k].length() ? news.text[k] : String("Zu dieser Meldung gibt es keinen weiteren Text.");
  fitBlock(news.title[k], body, HF, BF, 5, 40, 198, C_LBL);
}

void pageBreaking() {
  int w = tw("EILMELDUNG", &fB14) + 20;
  G->fillSmoothRoundRect(14, 10, w, 26, 7, C_RED);
  txt("EILMELDUNG", 24, 29, &fB14, C_LBL);
  txtR(brk.time, 306, 29, &fR17, C_SEC);
  if (!brk.active) { txtC("Keine Eilmeldung", 160, 120, &fB20, C_SEC); return; }
  static const lgfx::IFont *const HF[] = {&fB25, &fB20, &fB17, &fB14, &fB11};
  static const lgfx::IFont *const BF[] = {&fR17, &fR17, &fR14, &fR14, &fR11};
  fitBlock(brk.title, brk.text, HF, BF, 5, 46, 198, C_LBL);
}

void pageClock() {
  if (!clockValid()) {
    txtC("Uhrzeit", 160, 112, &fB20, C_LBL);
    txtC("wird geladen ...", 160, 142, &fR14, C_SEC);
    return;
  }
  time_t now = time(nullptr);
  struct tm l;
  localtime_r(&now, &l);
  char hm[6], ss[3];
  strftime(hm, sizeof hm, "%H:%M", &l);
  strftime(ss, sizeof ss, "%S", &l);
  int w1 = tw(hm, &fClock), w2 = tw(ss, &fB25), x = (W - w1 - 8 - w2) / 2;
  txt(hm, x, 112, &fClock, C_LBL);
  txt(ss, x + w1 + 8, 112, &fB25, C_SEC);
  String date = String(WDAY_LONG[l.tm_wday]) + ", " + l.tm_mday + ". " + MONTH[l.tm_mon];
  txtC(date, 160, 156, &fB20, C_LBL);
  txtC(String(l.tm_year + 1900) + "  ·  Kalenderwoche " + isoWeek(l), 160, 188, &fR17, C_SEC);
}

void pageSun() {
  header("Sonne");
  time_t now = time(nullptr), rise, set;
  if (!clockValid()) return noData("");
  long d = today();
  if (!sunTimes(d, cfg.lat, cfg.lon, rise, set)) return noData("Polartag oder -nacht");
  bool tomorrow = now > set;
  if (tomorrow && !sunTimes(d + 1, cfg.lat, cfg.lon, rise, set)) return noData("Polartag oder -nacht");
  const int cx = 160, hy = 132, rx = 120, ry = 80;
  for (int a = 0; a <= 180; a += 5) {  // day arc, dotted
    float r = a * PI / 180;
    G->fillSmoothCircle(cx - lroundf(rx * cos(r)), hy - lroundf(ry * sin(r)), 1, C_SEC);
  }
  if (!tomorrow && now >= rise) {  // daylight part of the arc, solid
    float f = float(now - rise) / float(set - rise);
    int px = cx - rx, py = hy;
    for (float a = 0; a <= f * 180; a += 2) {
      float r = a * PI / 180;
      int x = cx - lroundf(rx * cos(r)), y = hy - lroundf(ry * sin(r));
      G->drawWideLine(px, py, x, y, 1.5f, C_ORANGE);
      px = x; py = y;
    }
  }
  G->drawFastHLine(14, hy, 292, C_SEC);
  if (!tomorrow && now >= rise) {
    float f = float(now - rise) / float(set - rise), r = f * PI;
    int sx = cx - lroundf(rx * cos(r)), sy = hy - lroundf(ry * sin(r));
    G->fillSmoothCircle(sx, sy, 18, C_BG);
    sun(sx, sy, 4.0f);
  }
  String r1 = hhmm(rise), s1 = hhmm(set);
  G->fillTriangle(14, 166, 34, 166, 24, 154, C_ORANGE);
  txt(r1, 42, 168, &fB25, C_LBL);
  int ws = tw(s1, &fB25);
  txtR(s1, 306, 168, &fB25, C_LBL);
  G->fillTriangle(306 - ws - 28, 154, 306 - ws - 8, 154, 306 - ws - 18, 166, C_ORANGE);
  String foot;
  if (tomorrow) foot = "Morgen " + duration(set - rise) + " Std. hell";
  else if (now < rise) foot = "Heute " + duration(set - rise) + " Std. hell";
  else foot = "Noch " + duration(set - now) + " Std. hell";
  txtC(foot, 160, 196, &fR17, C_SEC);
}

void pageQr() {
  String url = "http://" + WiFi.localIP().toString() + "/";
  const int size = 132;
  G->fillSmoothRoundRect(14, 46, size + 12, size + 12, 8, C_LBL);  // light background with quiet zone
  G->qrcode(url.c_str(), 20, 52, size, 2);
  int x = 172;
  txt("Einstellungen", x, 66, &fB14, C_LBL);
  txt("QR scannen", x, 98, &fR14, C_SEC);
  txt("oder öffnen:", x, 118, &fR14, C_SEC);
  txt(String(HOSTNAME) + ".local", x, 152, &fR14, C_LBL);
  txt(WiFi.localIP().toString(), x, 176, &fR14, C_LBL);
}

void sparkline(const Quote &q, int x0, int y0, int w, int h, uint32_t col) {
  if (q.n < 2) return;
  float lo = q.prev, hi = q.prev;
  for (int i = 0; i < q.n; i++) { lo = min(lo, q.pts[i]); hi = max(hi, q.pts[i]); }
  if (hi - lo < 1e-3f) hi = lo + 1;
  auto Y = [&](float v) { return y0 + h - 1 - (int)lroundf((v - lo) / (hi - lo) * (h - 1)); };
  int yp = Y(q.prev);
  for (int x = x0; x < x0 + w; x += 6) G->drawFastHLine(x, yp, 3, C_SEC);  // previous close, dashed
  int slots = max((int)q.n, 34);
  int px = -1, py = 0;
  for (int i = 0; i < q.n; i++) {
    int x = x0 + i * (w - 1) / (slots - 1), y = Y(q.pts[i]);
    if (px >= 0) G->drawWideLine(px, py, x, y, 1.2f, col);
    px = x; py = y;
  }
}

void pageQuote(const Quote &q) {
  header(q.title);
  if (!q.has) return noData(q.err);
  txt(fmtNum(q.price, 2, true), 14, 92, &fB42, C_LBL);
  double p = pct(q);
  uint32_t col = p >= 0 ? C_GREEN : C_RED;
  String c = pctText(p);
  int w = tw(c, &fB17) + 40;
  G->fillSmoothRoundRect(14, 104, w, 32, 8, col);
  if (p >= 0) G->fillTriangle(24, 127, 38, 127, 31, 114, C_LBL); else G->fillTriangle(24, 114, 38, 114, 31, 127, C_LBL);
  txt(c, 44, 127, &fB17, C_LBL);
  sparkline(q, 14, 144, 292, 52, col);
}

void drawPage(int i) {
  switch (i) {
    case P_DSL: pageDsl(); break;
    case P_NOW: pageNow(); break;
    case P_DAYS: pageDays(); break;
    case P_RAIN: pageRain(); break;
    case P_NET: pageNet(); break;
    case P_DEP: pageDep(); break;
    case P_NEWS1: case P_NEWS2: case P_NEWS3:
      if (i == detailPage && i - P_NEWS1 < news.n) pageNewsDetail(i - P_NEWS1); else pageNews(i - P_NEWS1);
      break;
    case P_BREAK: pageBreaking(); break;
    case P_QR: pageQr(); break;
    case P_CLOCK: pageClock(); break;
    case P_SUN: pageSun(); break;
    case P_WASTE: pageWaste(); break;
    case P_DAX: pageQuote(quotes[0]); break;
    case P_NDQ: pageQuote(quotes[1]); break;
  }
}

// ---------------- footer: page dots and the "Vorlesen" button ----------------
const int BTN_X = 196, BTN_Y = 204, BTN_W = 116, BTN_H = 30;
bool pageOn(int p);

void speakerGlyph(int x, int cy, uint32_t col, bool waves) {
  G->fillRect(x, cy - 4, 5, 8, col);
  G->fillTriangle(x + 3, cy, x + 11, cy - 8, x + 11, cy + 8, col);
  if (waves) {
    G->drawArc(x + 11, cy, 6, 5, 300, 60, col);
    G->drawArc(x + 11, cy, 11, 10, 300, 60, col);
  }
}

void footer(int page) {
  if (millis() < toastUntil) {
    txt(toastText, 14, 225, &fR14, C_ORANGE);
  } else {
    int x = 18;
    for (int o = 0; o < P_COUNT; o++) {
      int p = cfg.order[o];
      if (!pageOn(p)) continue;
      G->fillSmoothCircle(x, 219, p == page ? 4 : 3, p == page ? C_LBL : C_TER);
      x += 11;
    }
  }
  int st = ttsState;
  G->fillSmoothRoundRect(BTN_X, BTN_Y, BTN_W, BTN_H, 15, st ? C_BLUE : C_CELL2);
  if (st == 2) {  // speaking: the button mutes
    speakerGlyph(BTN_X + 14, BTN_Y + 15, C_LBL, false);
    G->drawWideLine(BTN_X + 29, BTN_Y + 10, BTN_X + 37, BTN_Y + 20, 1.2f, C_LBL);
    G->drawWideLine(BTN_X + 37, BTN_Y + 10, BTN_X + 29, BTN_Y + 20, 1.2f, C_LBL);
  } else speakerGlyph(BTN_X + 14, BTN_Y + 15, !st && cfg.autoRead ? C_BLUE : C_LBL, !st && cfg.autoRead);  // blue waves: automatic reading on
  txt(st == 2 ? "Stumm" : st == 1 ? "Lädt ..." : "Vorlesen", BTN_X + 44, BTN_Y + 21, &fR14, C_LBL);
}

void renderFrame(LGFX_Sprite *s, int page) {
  G = s;
  Lock l;
  s->fillScreen(C_BG);
  drawPage(page);
  footer(page);
}

void message(const char *l1, const char *l2 = "", const char *l3 = "", const char *l4 = "") {
  G = cur;
  cur->fillScreen(C_BG);
  txt(l1, 14, 40, &fB20, C_LBL);
  txt(l2, 14, 90, &fR17, C_SEC);
  txt(l3, 14, 120, &fR17, C_SEC);
  txt(l4, 14, 150, &fR17, C_SEC);
  cur->pushSprite(0, 0);
}

// composite of the shown page and the neighbour: off = how far the shown page moved (negative = left)
void composite(int off) {
  tft.startWrite();
  cur->pushSprite(off, 0);
  if (off) nxt->pushSprite(off < 0 ? off + W : off - W, 0);
  tft.endWrite();
}

// animate from offset `from` to `to`; ease-out cubic
void animate(int from, int to) {
  const int FRAMES = 10;
  for (int f = 1; f <= FRAMES; f++) {
    float t = (float)f / FRAMES, e = 1 - (1 - t) * (1 - t) * (1 - t);
    composite(from + (int)lroundf(e * (to - from)));
  }
}

// ---------------- night mode and backlight ----------------
bool isNight() {
  if (!cfg.night || !clockValid() || cfg.nightFrom == cfg.nightTo) return false;
  time_t t = time(nullptr);
  struct tm l;
  localtime_r(&t, &l);
  int h = l.tm_hour;
  return cfg.nightFrom > cfg.nightTo ? (h >= cfg.nightFrom || h < cfg.nightTo) : (h >= cfg.nightFrom && h < cfg.nightTo);
}

unsigned long wakeUntil = 0;  // a touch lights the display for a while at night
bool displayDark = false;
bool asleep = false;          // standby: backlight off, the LED breathes, a noise or a touch wakes the display
void applyBrightness(bool force) {
  static int last = -1;
  // with standby the display is only lit after a wake-up, so "off at night" then means: lit as if touched
  bool night = isNight() && (long)(millis() - wakeUntil) >= 0 && !(cfg.sby && cfg.nightOff);
  int want = asleep ? 0 : night ? (cfg.nightOff ? 0 : max(1, (int)cfg.nightBr)) : max(4, (int)cfg.contrast);
  displayDark = want == 0;
  if (!force && want == last) return;
  last = want;
  tft.setBrightness(want);
}

// ---------------- touch ----------------
bool readTouch(int &x, int &y) {
  Wire.beginTransmission(TP_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(TP_ADDR, 5) != 5) return false;
  uint8_t d[5];
  for (auto &b : d) b = Wire.read();
  if ((d[0] & 0x0F) == 0) return false;
  int rx = ((d[1] & 0x0F) << 8) | d[2], ry = ((d[3] & 0x0F) << 8) | d[4];
  x = 319 - ry; y = rx;  // landscape (rotation 1)
  return true;
}

// ---------------- web interface ----------------
String ago(unsigned long okMs) {
  unsigned long m = (millis() - okMs) / 60000;
  if (m == 0) return "gerade aktualisiert";
  if (m < 60) return "vor " + String(m) + " Min.";
  return "vor " + String(m / 60) + " Std.";
}

void pageSummary(int i, String &value, String &status, bool &error) {
  bool has; unsigned long okMs; String err;
  if (i == P_DSL) { has = dsl.has; okMs = dsl.okMs; err = dsl.err; }
  else if (i == P_NET) { has = net.has; okMs = net.okMs; err = net.err; }
  else if (i == P_QR) { status = "http://" + WiFi.localIP().toString(); error = false; value = ""; return; }
  else if (i == P_CLOCK || i == P_SUN) {
    error = false; value = "";
    if (!clockValid()) { status = "Uhrzeit wird geladen …"; return; }
    status = "";
    time_t now = time(nullptr);
    struct tm l;
    localtime_r(&now, &l);
    if (i == P_CLOCK) {
      value = String(WDAY_LONG[l.tm_wday]) + ", " + l.tm_mday + ". " + MONTH[l.tm_mon] + " " + (l.tm_year + 1900) + "  ·  KW " + isoWeek(l);
      return;
    }
    time_t rise, set;
    if (!sunTimes(today(), cfg.lat, cfg.lon, rise, set)) { value = "Kein Auf- oder Untergang heute"; return; }
    value = "Aufgang " + hhmm(rise) + "  ·  Untergang " + hhmm(set) + "  ·  " + duration(set - rise) + " Std. hell";
    return;
  }
  else if (i >= P_NEWS1 && i <= P_NEWS3) { has = news.has && i - P_NEWS1 < news.n; okMs = news.okMs; err = news.err; }
  else if (i == P_BREAK) {
    error = brk.err.length() > 0;
    status = error ? "Fehler: " + brk.err : brk.has ? ago(brk.okMs) : String("Wird geprüft …");
    value = brk.active ? (brk.time.length() ? brk.time + "  " : String("")) + brk.title : String("Keine Eilmeldung, Seite erscheint nur bei Bedarf");
    return;
  }
  else if (i == P_NOW || i == P_DAYS || i == P_RAIN) { has = wx.has; okMs = wx.okMs; err = wx.err; }
  else if (i == P_DEP) {
    if (cfg.nStops == 0) { status = "Keine Haltestelle eingerichtet"; error = false; value = ""; return; }
    has = false; okMs = millis();
    for (int k = 0; k < cfg.nStops; k++) {
      if (deps[k].has) { has = true; if ((long)(deps[k].okMs - okMs) < 0) okMs = deps[k].okMs; }
      if (!err.length() && deps[k].err.length()) err = deps[k].err;
    }
  }
  else if (i == P_WASTE) {
    if (!cfg.wStreet.length()) { status = "Keine Adresse eingerichtet"; error = false; value = ""; return; }
    has = waste.has; okMs = waste.okMs; err = waste.err;
  }
  else { const Quote &q = quotes[i - P_DAX]; has = q.has; okMs = q.okMs; err = q.err; }
  error = err.length() > 0;
  status = error ? "Fehler: " + err + (has ? ", letzter Wert " + ago(okMs) : String("")) : has ? ago(okMs) : String("Wird geladen …");
  value = "";
  if (!has) return;
  switch (i) {
    case P_DSL: value = fmtNum(dsl.down, 1, false) + " ↓  " + fmtNum(dsl.up, 1, false) + " ↑ Mbit/s"; break;
    case P_NET:
      if (!net.online) { value = "Offline seit " + (net.since ? hhmm(net.since) : String("?")); break; }
      value = (net.ms >= 0 ? String(net.ms) + " ms" : String("Latenz unbekannt"));
      if (clockValid() && net.since)
        value += "  ·  letzter Ausfall " + whenText(net.lastOut ? net.lastOut : net.since) +
                 (net.lastOutSecs >= 0 ? " (" + spanText(net.lastOutSecs) + ")" : String(""));
      break;
    case P_NEWS1: case P_NEWS2: case P_NEWS3: {
      int k = i - P_NEWS1;
      value = (news.time[k].length() ? news.time[k] + "  " : String("")) + news.title[k];
      break;
    }
    case P_NOW: value = fmtNum(wx.temp, 1, false) + " °C, " + weatherText(wx.code); break;
    case P_DAYS:
      for (int d = 0; d < 3; d++) {
        if (d) value += "   ";
        struct tm t;
        localtime_r(&wx.dayT[d], &t);
        value += (d == 0 ? String("Heute") : String(WDAY[t.tm_wday])) + " " + deg(wx.dayHi[d]) + " / " + deg(wx.dayLo[d]);
      }
      break;
    case P_RAIN: {
      time_t at;
      int st = rainState(at);
      if (st == 0) value = "Kein Regen in den nächsten 24 Std.";
      else if (st == 1) value = "Regen in " + duration(at - time(nullptr)) + " Std. (ca. " + hhmm(at) + " Uhr)";
      else if (st == 2) value = at ? "Regnet noch " + duration(at - time(nullptr)) + " Std." : String("Es regnet, kein Ende in Sicht");
      break;
    }
    case P_DEP:
      for (int k = 0; k < cfg.nStops; k++) {
        if (k) value += "  ·  ";
        value += (cfg.stops[k].line.length() ? cfg.stops[k].line : cfg.stops[k].name) + ": " + (deps[k].has ? depText(k, ", ") : String("?"));
      }
      break;
    case P_WASTE:
      for (int k = 0; k < WASTE_N; k++) {
        if (k) value += "  ·  ";
        value += String(WASTE_NAME[k]) + " " + collectionText(nextCollection(k));
      }
      break;
    default: {
      const Quote &q = quotes[i - P_DAX];
      value = fmtNum(q.price, 2, true) + "  " + pctText(pct(q));
    }
  }
}

void sendState() {
  JsonDocument d;
  {
    Lock l;
    JsonArray pages = d["pages"].to<JsonArray>();
    for (int o = 0; o < P_COUNT; o++) {
      int i = cfg.order[o];
      String v, s; bool e;
      pageSummary(i, v, s, e);
      JsonObject p = pages.add<JsonObject>();
      p["k"] = PAGE_KEY[i]; p["n"] = PAGE_NAME[i]; p["on"] = cfg.pages[i]; p["t"] = cfg.secs[i]; p["v"] = v; p["s"] = s; p["e"] = e;
    }
    JsonObject c = d["cfg"].to<JsonObject>();
    c["br"] = cfg.contrast; c["place"] = cfg.place;
    c["lat"] = String(cfg.lat, 4); c["lon"] = String(cfg.lon, 4); c["router"] = cfg.router;
    stopsToJson(c["stops"].to<JsonArray>());
    c["dt"] = cfg.depTitle; c["ws"] = cfg.wStreet; c["wn"] = cfg.wNo; c["wa"] = cfg.wAdd; c["wl"] = cfg.wLabel;
    c["nt"] = cfg.night; c["nf"] = cfg.nightFrom; c["ne"] = cfg.nightTo; c["nb"] = cfg.nightBr; c["noff"] = cfg.nightOff;
    c["tts"] = cfg.tts; c["voice"] = cfg.voice; c["vol"] = cfg.vol; c["auto"] = cfg.autoRead;
    c["sby"] = cfg.sby; c["sens"] = cfg.sens; c["cyc"] = cfg.cycles; c["thr"] = (int)lroundf(micThreshold());
    c["alarm"] = cfg.alarm;
    JsonArray vs = c["voices"].to<JsonArray>();
    for (int k = 0; k < VOICE_N; k++) { JsonObject v = vs.add<JsonObject>(); v["id"] = VOICE_ID[k]; v["n"] = VOICE_NAME[k]; }
  }
  JsonObject s = d["sys"].to<JsonObject>();
  s["ver"] = FW_VERSION; s["ota"] = strlen(OTA_PASSWORD) > 0; s["night"] = isNight();
  s["ip"] = WiFi.localIP().toString(); s["gw"] = WiFi.gatewayIP().toString(); s["rssi"] = WiFi.RSSI();
  s["heap"] = ESP.getFreeHeap(); s["up"] = millis() / 1000; s["ssid"] = WiFi.SSID(); s["host"] = HOSTNAME; s["speaking"] = ttsState;
  s["asleep"] = asleep;
  String out;
  serializeJson(d, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

void handleConfig() {
  bool wxChanged = false, routerChanged = false, wasteChanged = false, stopsChanged = false;
  {
    Lock l;
    float oldLat = cfg.lat, oldLon = cfg.lon;
    String oldRouter = cfg.router;
    for (int i = 0; i < P_COUNT; i++) {
      String k = String("p_") + PAGE_KEY[i];
      if (server.hasArg(k)) cfg.pages[i] = server.arg(k) == "1";
      String t = String("t_") + PAGE_KEY[i];
      if (server.hasArg(t)) cfg.secs[i] = constrain(server.arg(t).toInt(), 2, 60);
    }
    if (server.hasArg("order")) setOrder(server.arg("order"));
    if (server.hasArg("sec"))
      for (int i = 0; i < P_COUNT; i++) cfg.secs[i] = constrain(server.arg("sec").toInt(), 2, 60);
    if (server.hasArg("br")) cfg.contrast = constrain(server.arg("br").toInt(), 0, 255);
    if (server.hasArg("nt")) cfg.night = server.arg("nt") == "1";
    if (server.hasArg("nf")) cfg.nightFrom = constrain(server.arg("nf").toInt(), 0, 23);
    if (server.hasArg("ne")) cfg.nightTo = constrain(server.arg("ne").toInt(), 0, 23);
    if (server.hasArg("nb")) cfg.nightBr = constrain(server.arg("nb").toInt(), 0, 255);
    if (server.hasArg("noff")) cfg.nightOff = server.arg("noff") == "1";
    if (server.hasArg("dt")) { cfg.depTitle = server.arg("dt"); cfg.depTitle.trim(); cfg.depTitle = cfg.depTitle.substring(0, 8); }
    if (server.hasArg("ws")) {
      cfg.wStreet = server.arg("ws").substring(0, 10);
      cfg.wNo = server.arg("wn").substring(0, 10);
      cfg.wAdd = server.arg("wa").substring(0, 10);
      cfg.wLabel = server.arg("wl").substring(0, 60);
      wasteChanged = true;
    }
    if (server.hasArg("stops")) {
      JsonDocument s;
      if (!deserializeJson(s, server.arg("stops")) && s.is<JsonArray>()) { stopsFromJson(s.as<JsonArrayConst>()); stopsChanged = true; }
    }
    if (server.hasArg("place")) { String p = server.arg("place"); p.trim(); if (p.length()) cfg.place = p.substring(0, 20); }
    if (server.hasArg("lat") || server.hasArg("lon")) {
      String la = server.hasArg("lat") ? server.arg("lat") : String(cfg.lat, 4), lo = server.hasArg("lon") ? server.arg("lon") : String(cfg.lon, 4);
      la.replace(',', '.'); lo.replace(',', '.');
      float lat = la.toFloat(), lon = lo.toFloat();
      if (lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180 && (lat != 0 || lon != 0)) { cfg.lat = lat; cfg.lon = lon; }
    }
    if (server.hasArg("router")) { cfg.router = server.arg("router"); cfg.router.trim(); }
    if (server.hasArg("tts")) { cfg.tts = server.arg("tts"); cfg.tts.trim(); cfg.tts = cfg.tts.substring(0, 80); }
    if (server.hasArg("voice")) cfg.voice = server.arg("voice").substring(0, 48);
    if (server.hasArg("vol")) cfg.vol = constrain(server.arg("vol").toInt(), 0, 100);
    if (server.hasArg("auto")) { cfg.autoRead = server.arg("auto") == "1"; if (!cfg.autoRead) stopSpeech(); }
    if (server.hasArg("sby")) cfg.sby = server.arg("sby") == "1";
    if (server.hasArg("sens")) cfg.sens = constrain(server.arg("sens").toInt(), 0, 10);
    if (server.hasArg("cyc")) cfg.cycles = constrain(server.arg("cyc").toInt(), 1, 10);
    if (server.hasArg("alarm")) cfg.alarm = server.arg("alarm") == "1";
    saveConfig();
    wxChanged = cfg.lat != oldLat || cfg.lon != oldLon;
    routerChanged = cfg.router != oldRouter;
    if (wxChanged) wx.has = false;
    if (routerChanged) { dsl.has = false; net.since = 0; }
    if (wasteChanged) { waste.has = false; waste.err = ""; }
    if (stopsChanged) for (int k = 0; k < MAX_STOPS; k++) deps[k] = Departures();
  }
  if (wxChanged) nextWx = millis();
  if (routerChanged) { nextDsl = millis(); nextNet = millis(); }
  if (wasteChanged) nextWaste = millis();
  if (stopsChanged) for (int k = 0; k < MAX_STOPS; k++) nextDep[k] = millis();
  applyBrightness(true);
  redrawNow = true;
  sendState();
}

void handleScreen() {  // PNG of the page currently shown, or of page ?p=<key> (&more=1: news detail view)
  size_t len = 0;
  LGFX_Sprite *src = cur;
  int p = server.hasArg("p") ? pageByKey(server.arg("p")) : -1;
  if (p >= 0) {
    int keep = detailPage;
    if (server.hasArg("more")) detailPage = p;
    renderFrame(nxt, p);
    detailPage = keep;
    src = nxt;
  }
  void *png = src->createPng(&len, 0, 0, W, H);
  if (!png) { server.send(500, "text/plain", "no memory"); return; }
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "image/png", (const char *)png, len);
  free(png);
}

int curPage = -1;
void handleSpeak() {  // POST /api/speak [text=...]: read the given text or the current page
  String t = server.hasArg("text") ? server.arg("text").substring(0, 1500) : speechText(curPage < 0 ? P_CLOCK : curPage);
  if (ttsState) stopSpeech();
  else speak(t);
  server.send(200, "text/plain", "ok");
}

void handleWifiReset() {
  server.send(200, "text/plain", "ok");
  delay(500);
  WiFiManager wm;
  wm.resetSettings();
  ESP.restart();
}

// ---------------- firmware update over WLAN ----------------
void otaScreen(const char *title, const String &line, int pct) {
  G = cur;
  cur->fillScreen(C_BG);
  txt(title, 14, 60, &fB25, C_LBL);
  txt(line, 14, 110, &fR17, C_SEC);
  if (pct >= 0) {
    cur->fillSmoothRoundRect(14, 140, 292, 16, 8, C_CELL2);
    if (pct > 0) cur->fillSmoothRoundRect(14, 140, max(16, pct * 292 / 100), 16, 8, C_BLUE);
  }
  cur->pushSprite(0, 0);
}

void setupOta() {
  ArduinoOTA.setHostname(HOSTNAME);
  if (strlen(OTA_PASSWORD)) ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([] {
    stopSpeech();
    tft.setBrightness(max(4, (int)cfg.contrast));
    otaScreen("Update", "Neue Firmware wird geladen", 0);
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    static int lastPct = -1;
    int p = total ? done * 100 / total : 0;
    if (p != lastPct) { lastPct = p; otaScreen("Update", String(p) + " %", p); }
  });
  ArduinoOTA.onEnd([] { otaScreen("Update fertig", "JADE startet neu ...", 100); });
  ArduinoOTA.onError([](ota_error_t e) {
    const char *why = e == OTA_AUTH_ERROR ? "Falsches Passwort" : e == OTA_BEGIN_ERROR ? "Kein Platz" :
                      e == OTA_CONNECT_ERROR ? "Verbindung" : e == OTA_RECEIVE_ERROR ? "Empfang" : "Abschluss";
    otaScreen("Update fehlgeschlagen", why, -1);
    delay(3000);
    applyBrightness(true);
    redrawNow = true;
  });
  ArduinoOTA.begin();
}

// ---------------- background fetching (core 0) ----------------
bool due(unsigned long t) { return (long)(millis() - t) >= 0; }
bool needWeather() { return cfg.pages[P_NOW] || cfg.pages[P_DAYS] || cfg.pages[P_RAIN]; }

bool pageOn(int p) {
  if (!cfg.pages[p]) return false;
  if (p == P_DEP) return cfg.nStops > 0;
  if (p == P_WASTE) return cfg.wStreet.length() > 0;
  if (p >= P_NEWS1 && p <= P_NEWS3) return !news.has || p - P_NEWS1 < news.n;
  if (p == P_BREAK) return brk.active && millis() - brk.since < BREAK_MAX;  // only while there is breaking news
  return true;
}

void fetchOne() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (cfg.pages[P_BREAK] && due(nextBreak)) { nextBreak = millis() + (fetchBreaking() ? BREAK_EVERY : 2 * RETRY); return; }
  if (cfg.pages[P_NET] && due(nextNet)) { nextNet = millis() + (fetchNet() ? NET_EVERY : RETRY); return; }
  bool wantNews = cfg.pages[P_NEWS1] || cfg.pages[P_NEWS2] || cfg.pages[P_NEWS3];
  if (wantNews && due(nextNews)) { nextNews = millis() + (fetchNews() ? NEWS_EVERY : 5 * RETRY); return; }
  if (cfg.pages[P_DSL] && due(nextDsl)) { nextDsl = millis() + (fetchDsl() ? DSL_EVERY : RETRY); return; }
  if (needWeather() && due(nextWx)) { nextWx = millis() + (fetchWeather() ? WX_EVERY : RETRY); return; }
  if (cfg.pages[P_DEP])
    for (int i = 0; i < cfg.nStops; i++)
      if (due(nextDep[i])) { nextDep[i] = millis() + (fetchDepartures(i) ? DEP_EVERY : RETRY); return; }
  if (pageOn(P_WASTE) && due(nextWaste)) { nextWaste = millis() + (fetchWaste() ? WASTE_EVERY : 5 * RETRY); return; }
  for (int i = 0; i < 2; i++)
    if (cfg.pages[P_DAX + i] && due(nextQuote[i])) { nextQuote[i] = millis() + (fetchQuote(i) ? QUOTE_EVERY : RETRY); return; }
}

void fetchTask(void *) {
  for (;;) {
    fetchOne();
    delay(100);
  }
}

// ---------------- audio ----------------
void setupAudio() {
  pinMode(AMP_EN, OUTPUT);
  digitalWrite(AMP_EN, HIGH);  // amplifier off until something is spoken
  i2s.setPins(I2S_BCK, I2S_WS, I2S_DOUT, I2S_DIN, I2S_MCK);
  if (!i2s.begin(I2S_MODE_STD, EXAMPLE_SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) Serial.println("I2S init failed");
  else if (es8311_codec_init() != ESP_OK) Serial.println("ES8311 init failed");
  else xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, 1, nullptr, 1);
}

// ---------------- main ----------------
// next / previous page in display order; cur < 0 starts at the top
int stepPage(int from, int dir) {
  int pos = -1;
  for (int o = 0; o < P_COUNT; o++) if (cfg.order[o] == from) pos = o;
  if (pos < 0 && dir < 0) pos = 0;
  for (int k = 1; k <= P_COUNT; k++) {
    int p = cfg.order[((pos + dir * k) % P_COUNT + P_COUNT) % P_COUNT];
    if (pageOn(p)) return p;
  }
  return P_CLOCK;
}

void setup() {
  Serial.begin(115200);
  mtx = xSemaphoreCreateRecursiveMutex();
  rgbLedWrite(LED_PIN, 0, 0, 0);
  tft.init();
  tft.setRotation(1);
  for (auto *s : {&sA, &sB}) { s->setPsram(true); s->setColorDepth(16); s->createSprite(W, H); }
  loadConfig();
  applyBrightness(true);
  Wire.begin(I2C_SDA, I2C_SCL, 400000);
  pinMode(TP_RST, OUTPUT); digitalWrite(TP_RST, LOW); delay(10); digitalWrite(TP_RST, HIGH);
  setupAudio();
  message("JADE", "Verbinde mit WLAN ...");

  WiFi.setHostname(HOSTNAME);
  WiFiManager wm;
  wm.setHostname(HOSTNAME);
  wm.setConnectTimeout(20);
  wm.setAPCallback([](WiFiManager *) {
    Serial.println("Setup-Hotspot aktiv: " + String(AP_NAME));
    G = cur;
    cur->fillScreen(C_BG);
    txt("WLAN einrichten", 14, 34, &fB20, C_LBL);
    cur->fillSmoothRoundRect(14, 50, 132, 132, 8, C_LBL);
    cur->qrcode((String("WIFI:S:") + AP_NAME + ";T:nopass;;").c_str(), 20, 56, 120, 2);
    txt("1. QR scannen oder", 160, 70, &fR14, C_SEC);
    txt("mit dem WLAN", 160, 92, &fR14, C_SEC);
    txt(AP_NAME, 160, 114, &fB14, C_LBL);
    txt("verbinden", 160, 136, &fR14, C_SEC);
    txt("2. 192.168.4.1", 160, 168, &fR14, C_SEC);
    txt("öffnen", 176, 190, &fR14, C_SEC);
    cur->pushSprite(0, 0);
  });
  if (!wm.autoConnect(AP_NAME)) ESP.restart();
  WiFi.setSleep(false);  // snappier web interface and audio download

  configTzTime(TZ_BERLIN, "de.pool.ntp.org", "pool.ntp.org");
  setupOta();  // also starts mDNS
  MDNS.addService("http", "tcp", 80);
  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", INDEX_HTML); });
  server.on("/api/state", HTTP_GET, sendState);
  server.on("/api/config", HTTP_POST, handleConfig);
  server.on("/api/speak", HTTP_POST, handleSpeak);
  server.on("/screen", HTTP_GET, handleScreen);
  server.on("/api/breaking", HTTP_POST, [] {  // test: show a sample breaking news item with the warning tone
    if (!cfg.pages[P_BREAK]) { server.send(409, "text/plain", "page off"); return; }
    {
      Lock l;
      brk.id = "test"; brk.time = clockValid() ? hhmm(time(nullptr)) : String("");
      brk.title = "Probe: So sieht eine Eilmeldung auf JADE Touch aus";
      brk.text = "Echte Eilmeldungen kommen von tagesschau.de. Diese Testmeldung verschwindet nach drei Minuten.";
      brk.active = true; brk.test = true; brk.since = millis();
    }
    brkAlert = true;
    server.send(200, "text/plain", "ok");
  });
  server.on("/api/mic", HTTP_GET, [] {  // level meter for the sensitivity setting
    float m = micMax; micMax = -96;
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", String("{\"l\":") + (int)lroundf(m) + ",\"t\":" + (int)lroundf(micThreshold()) + ",\"s\":" + asleep + "}");
  });
  server.on("/wifi", HTTP_POST, handleWifiReset);
  server.begin();

  String ip = WiFi.localIP().toString();
  Serial.println("WLAN verbunden, IP " + ip + ", http://" + HOSTNAME + ".local");
  message("WLAN verbunden", "Einstellungen im Browser:", (String(HOSTNAME) + ".local").c_str(), ip.c_str());
  xTaskCreatePinnedToCore(fetchTask, "fetch", 16384, nullptr, 1, nullptr, 0);
  delay(3000);
}

Touch touch;
bool wakeFromStandby = false;
int pendingRead = -1;  // page to read aloud as soon as the speech output is free

unsigned long brkHoldUntil = 0;  // a new breaking news item stays at least BREAK_HOLD
bool alertPending = false;

unsigned long pageMs(int p) {  // how long a page stays
  if (p == detailPage && p >= P_NEWS1 && p <= P_NEWS3) {  // average reading speed, about 180 words a minute
    String t = news.title[p - P_NEWS1] + " " + news.text[p - P_NEWS1];
    int words = 1;
    for (unsigned i = 0; i < t.length(); i++) if (t[i] == ' ') words++;
    return constrain(words * 60000UL / 180 + 2000, 6000UL, 45000UL);
  }
  return cfg.secs[p] * 1000UL;
}

void pageShown(int p) {  // called whenever a new page appears
  if (p != detailPage) detailPage = -1;
  if (cfg.autoRead && !isNight() && cfg.tts.length()) pendingRead = p;
}

// ---- standby ----
uint8_t cyclesLeft = 1;           // runs through all pages until standby
unsigned long sleptAt = 0;

void breathe() {  // the rear LED breathes calmly while the display sleeps (about 12 breaths a minute)
  static int last = -1;
  float t = (millis() - sleptAt) % 5000 / 5000.0f, v = 0.5f - 0.5f * cosf(t * 2 * PI);
  int b = (int)lroundf(v * v * 28);
  if (b != last) { rgbLedWrite(LED_PIN, 0, b / 3, b); last = b; }
}

void goToSleep() {
  stopSpeech();
  pendingRead = -1;
  asleep = true;
  sleptAt = millis();
  applyBrightness(true);
}

void setAutoRead(bool on) {
  { Lock l; cfg.autoRead = on; saveConfig(); }
  toast(on ? "Automatisch vorlesen: ein" : "Automatisch vorlesen: aus");
}

void loop() {
  ArduinoOTA.handle();
  server.handleClient();

  static unsigned long shownAt = 0, lastDraw = 0;
  static int dragDir = 0;     // neighbour rendered into nxt: +1 next, -1 previous
  static bool dragging = false;

  // ---- touch: swipe to change pages, tap the button to read aloud ----
  int x, y;
  bool down = readTouch(x, y);
  if (down && !touch.down) {
    touch = {true, x, y, x, y, millis()};
    dragging = false; dragDir = 0;
    cyclesLeft = cfg.cycles;  // someone is using the display: the standby countdown starts again
    if (asleep) {             // the first touch only wakes the display
      wakeFromStandby = true;
      touch.down = false;
      while (readTouch(x, y)) delay(20);
      return;
    }
    if (displayDark || (isNight() && (long)(millis() - wakeUntil) >= 0 && cfg.nightOff)) {  // first touch at night only wakes
      wakeUntil = millis() + 30000;
      applyBrightness(true);
      touch.down = false;
      while (readTouch(x, y)) delay(20);
      return;
    }
    if (isNight()) { wakeUntil = millis() + 30000; applyBrightness(true); }
  } else if (down && touch.down) {
    touch.x = x; touch.y = y;
    int dx = x - touch.x0, dy = y - touch.y0;
    if (!dragging && abs(dx) > 12 && abs(dx) > abs(dy)) dragging = true;
    if (dragging) {
      int dir = dx < 0 ? 1 : -1;
      if (dir != dragDir) { dragDir = dir; renderFrame(nxt, stepPage(curPage, dir)); }
      composite(constrain(dx, -W, W));
    }
  } else if (!down && touch.down) {
    touch.down = false;
    int dx = touch.x - touch.x0, dy = touch.y - touch.y0;
    unsigned long dt = millis() - touch.t0;
    if (dragging) {
      dragging = false;
      if (abs(dx) > 80 || (abs(dx) > 30 && dt < 300)) {  // far enough or a quick flick: change page
        stopSpeech();
        animate(dx, dx < 0 ? -W : W);
        std::swap(cur, nxt);
        curPage = stepPage(curPage, dragDir);
        pageShown(curPage);
      } else animate(dx, 0);  // snap back
      shownAt = lastDraw = millis();
      return;
    }
    if (abs(dx) < 15 && abs(dy) < 15 && touch.x0 >= BTN_X - 10 && touch.y0 >= BTN_Y - 14) {  // the button
      pendingRead = -1;
      if (dt >= 700) {  // long press: switch automatic reading on or off
        setAutoRead(!cfg.autoRead);
        if (!cfg.autoRead) stopSpeech();
        else if (!ttsState) speak(speechText(curPage));
      } else if (ttsState) {  // "Stumm": stop, and end automatic reading
        stopSpeech();
        if (cfg.autoRead) setAutoRead(false);
      } else speak(speechText(curPage));
      shownAt = millis();
      redrawNow = true;
    } else if (abs(dx) < 15 && abs(dy) < 15 && curPage >= P_NEWS1 && curPage <= P_NEWS3 && curPage - P_NEWS1 < news.n) {
      // tap on a headline: more about it (tap again: back to the headline)
      stopSpeech();
      detailPage = detailPage == curPage ? -1 : curPage;
      pendingRead = detailPage >= 0 && cfg.autoRead && cfg.tts.length() ? curPage : -1;
      renderFrame(cur, curPage);
      cur->pushSprite(0, 0);
      shownAt = lastDraw = millis();
    }
  }
  if (touch.down) return;  // keep the finger in control

  // ---- breaking news: interrupt everything, wake up, warning tone ----
  if (brk.test && millis() - brk.since > 180000) { Lock l; brk.test = false; brk.active = false; }
  if (brkAlert) {
    brkAlert = false;
    if (pageOn(P_BREAK)) {
      stopSpeech();
      pendingRead = -1;
      detailPage = -1;
      if (asleep) { asleep = false; rgbLedWrite(LED_PIN, 0, 0, 0); }
      cyclesLeft = cfg.cycles;
      wakeUntil = millis() + BREAK_HOLD;  // full brightness at night, too
      curPage = P_BREAK;
      renderFrame(cur, curPage);
      cur->pushSprite(0, 0);
      applyBrightness(true);
      brkHoldUntil = millis() + BREAK_HOLD;
      shownAt = lastDraw = millis();
      alertPending = true;
    }
  }
  if (alertPending && !ttsState) {
    alertPending = false;
    bool readIt = cfg.autoRead && cfg.tts.length() && !isNight();
    if (cfg.alarm && !isNight()) alertAndSpeak(readIt ? speechText(P_BREAK) : String(""));  // quiet at night
    else if (readIt) speak(speechText(P_BREAK));
  }

  // ---- standby: wait for a noise, a touch or speech ----
  if (asleep) {
    if (wakeFromStandby || !cfg.sby || ttsState || (long)(micLoudAt - sleptAt) > 500) {
      wakeFromStandby = false;
      asleep = false;
      rgbLedWrite(LED_PIN, 0, 0, 0);
      cyclesLeft = cfg.cycles;
      curPage = stepPage(-1, 1);  // start again with the first page
      renderFrame(cur, curPage);
      cur->pushSprite(0, 0);
      applyBrightness(true);
      pageShown(curPage);
      shownAt = lastDraw = millis();
    } else {
      breathe();
      delay(20);
    }
    return;
  }

  static int lastTts = 0;  // after reading aloud the page gets its full display time again
  if (lastTts && !ttsState) shownAt = millis();
  lastTts = ttsState;

  // ---- automatic page change (paused while reading aloud) ----
  bool hold = curPage == P_BREAK && (long)(millis() - brkHoldUntil) < 0;
  if (curPage < 0 || (!ttsState && !hold && millis() - shownAt >= pageMs(curPage)) || !pageOn(curPage)) {
    int nx = stepPage(curPage, 1);
    if (cfg.sby && curPage >= 0 && nx == stepPage(-1, 1)) {  // one run through all pages is complete
      if (cyclesLeft <= 1) { goToSleep(); return; }
      cyclesLeft--;
    }
    if (curPage < 0 || nx == curPage) { renderFrame(cur, nx); cur->pushSprite(0, 0); }
    else { renderFrame(nxt, nx); dragDir = 1; animate(0, -W); std::swap(cur, nxt); }
    curPage = nx;
    pageShown(curPage);
    shownAt = lastDraw = millis();
    return;
  }

  if (pendingRead >= 0 && !ttsState) {  // automatic reading of the page just shown
    if (pendingRead == curPage) speak(speechText(curPage));
    pendingRead = -1;
  }

  if (redrawNow || millis() - lastDraw >= 1000) {  // clock, countdowns, button state, night mode
    redrawNow = false;
    applyBrightness(false);
    renderFrame(cur, curPage);
    cur->pushSprite(0, 0);
    lastDraw = millis();
  }
  delay(5);
}
