// JADE – Just another DevicE. Info display for ideaspark NodeMCU ESP8266 with 0.96" OLED (SSD1306, SDA=GPIO12, SCL=GPIO14)
// Pages: DSL line speed (FRITZ!Box UPnP), current weather, 3-day forecast, rain countdown (Open-Meteo),
// internet latency and last outage, public transport departures (Transitous / MOTIS), waste collection
// dates (AWB Köln), world news (tagesschau), QR code to this settings page, DAX and NASDAQ Composite (Yahoo Finance).
// Web settings at http://jade.local (iOS Settings style). WLAN setup via hotspot "JADE-Setup".
// Firmware updates over WLAN with ArduinoOTA (password in secrets.h, see README).

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <ArduinoOTA.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <WiFiManager.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <U8g2lib.h>
#include <qrcode.h>
#include <time.h>
#include "web.h"
#include "types.h"
#if __has_include("secrets.h")
#include "secrets.h"  // not in git: #define OTA_PASSWORD "..."
#endif
#ifndef OTA_PASSWORD
#define OTA_PASSWORD ""
#endif

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, /*clock=*/14, /*data=*/12);
ESP8266WebServer server(80);

const char *HOSTNAME = "jade";
const char *FW_VERSION = "2.4";
const char *TZ_BERLIN = "CET-1CEST,M3.5.0,M10.5.0/3";
const unsigned long DSL_EVERY = 10UL * 60000, WX_EVERY = 10UL * 60000, QUOTE_EVERY = 2UL * 60000, DEP_EVERY = 60000, WASTE_EVERY = 3UL * 3600000,
                    NET_EVERY = 30000, NEWS_EVERY = 15UL * 60000, RETRY = 60000;
const char *NEWS_URL = "https://www.tagesschau.de/ausland/index~rss2.xml";  // world news, editorial order
const int NEWS_N = 3;
const int MAX_STOPS = 3;

// New pages go at the end of the enum so saved keys stay valid; the display order is cfg.order.
enum { P_DSL, P_NET, P_NOW, P_DAYS, P_RAIN, P_DEP, P_WASTE, P_NEWS1, P_NEWS2, P_NEWS3, P_DAX, P_NDQ, P_QR, P_CLOCK, P_SUN, P_COUNT };
const char *const PAGE_KEY[P_COUNT] = {"dsl", "net", "now", "days", "rain", "dep", "waste", "news1", "news2", "news3", "dax", "ndq", "qr",
                                       "clock", "sun"};
const char *const PAGE_NAME[P_COUNT] = {"DSL-Leitung", "Internet", "Wetter aktuell", "3-Tage-Vorhersage", "Regen", "Abfahrten",
                                        "Müllabfuhr", "Nachricht 1", "Nachricht 2", "Nachricht 3", "DAX", "NASDAQ Composite", "QR-Code für Einstellungen",
                                        "Uhrzeit und Datum", "Sonne"};
const uint8_t DEFAULT_ORDER[P_COUNT] = {P_CLOCK, P_DSL, P_NET, P_NOW, P_DAYS, P_RAIN, P_SUN, P_DEP, P_WASTE,
                                        P_NEWS1, P_NEWS2, P_NEWS3, P_DAX, P_NDQ, P_QR};
const int WASTE_N = 3;
const char *const WASTE_TYPE[WASTE_N] = {"grey", "wertstoff", "blue"};  // AWB Köln bin types
const char *const WASTE_NAME[WASTE_N] = {"Restmüll", "Gelbe Tonne", "Altpapier"};
const char *const WDAY[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
const char *const WDAY_LONG[7] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
const char *const MONTH[12] = {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember"};

// ---------------- configuration ----------------
struct Config {
  bool pages[P_COUNT];               // all on by default (set in loadConfig)
  uint8_t order[P_COUNT];            // display order, page indices
  uint8_t secs[P_COUNT];            // display time per page in seconds, 2..60
  uint8_t contrast = 200;
  String place = "Köln";
  float lat = 50.941, lon = 6.958;  // Köln, city centre (change in the web interface)
  String router = "";               // empty = default gateway (FRITZ!Box)
  Stop stops[MAX_STOPS];
  uint8_t nStops = 0;
  bool night = true;                // dim the display at night
  uint8_t nightFrom = 22, nightTo = 6, nightBr = 0;
  bool nightOff = false;            // switch the display off instead of dimming
  String depTitle = "";             // short operator name shown as a logo badge, e.g. "KVB"; empty = "Abfahrten"
  String wStreet = "", wNo = "", wAdd = "", wLabel = "";  // AWB Köln street code, house number, addition, display text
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
  for (int i = 0; i < P_COUNT; i++) {  // pages added in a later firmware: insert after their default predecessor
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
  File f = LittleFS.open("/config.json", "r");
  for (int i = 0; i < P_COUNT; i++) { cfg.secs[i] = 7; cfg.pages[i] = true; cfg.order[i] = DEFAULT_ORDER[i]; }
  if (!f) return;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, f);
  f.close();
  if (e) return;
  if (d["pages"].is<JsonObject>()) {
    for (int i = 0; i < P_COUNT; i++) cfg.pages[i] = d["pages"][PAGE_KEY[i]] | true;
  } else {  // config from the first firmware version
    cfg.pages[P_DSL] = d["showDsl"] | true;
    cfg.pages[P_NOW] = d["showTemp"] | true;
    cfg.pages[P_DAX] = d["showDax"] | true;
  }
  int oldSec = constrain((int)(d["pageSec"] | 7), 2, 60);  // one value for all pages before 2.2
  for (int i = 0; i < P_COUNT; i++) cfg.secs[i] = constrain((int)(d["secs"][PAGE_KEY[i]] | oldSec), 2, 60);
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
  File f = LittleFS.open("/config.json", "w");
  if (f) { serializeJson(d, f); f.close(); }
}

// HTTPS client with small buffers: both servers (Yahoo, Transitous) support TLS max fragment length,
// so 1 KB instead of the default 16 KB receive buffer. That keeps ~15 KB heap free during a request.
BearSSL::WiFiClientSecure *tlsClient() {
  BearSSL::WiFiClientSecure *c = new BearSSL::WiFiClientSecure;
  c->setInsecure();  // public, read-only data; no certificate store on the ESP
  c->setBufferSizes(1024, 1024);
  return c;
}

// ---------------- data ----------------
struct { bool has = false; float down = 0, up = 0; unsigned long okMs = 0; String err; } dsl;

struct {
  bool has = false; unsigned long okMs = 0; String err;
  float temp = 0; int code = 0; bool isDay = true;
  time_t dayT[3] = {0, 0, 0}; int dayCode[3] = {0, 0, 0}; float dayHi[3] = {0, 0, 0}, dayLo[3] = {0, 0, 0}; int dayPop[3] = {0, 0, 0};
  time_t rainT0 = 0; uint8_t rainN = 0; uint8_t rain[96];  // precipitation per 15 min in 0.1 mm
} wx;

Quote quotes[2] = {{"DAX", "%5EGDAXI", false, 0, "", 0, 0, 0, {}}, {"NASDAQ Comp.", "%5EIXIC", false, 0, "", 0, 0, 0, {}}};

Departures deps[MAX_STOPS];

// next two collection days per bin type, as days since 1970 (local calendar date)
struct { bool has = false; unsigned long okMs = 0; String err; long day[WASTE_N][2]; } waste;
unsigned long nextWaste = 0;

// internet connection: latency (TCP handshake to 1.1.1.1) and FRITZ!Box connection state
struct {
  bool has = false; unsigned long okMs = 0; String err;
  int ms = -1; uint8_t n = 0; uint16_t hist[40];  // latency history, oldest first
  bool online = true; time_t since = 0;           // since: start of the current connection (or of the outage)
  time_t lastOut = 0; long lastOutSecs = -1;      // last outage seen by JADE itself, with duration (-1 unknown)
} net;

struct { bool has = false; unsigned long okMs = 0; String err; String title[NEWS_N], time[NEWS_N]; uint8_t n = 0; } news;

unsigned long nextNet = 0, nextNews = 0;
unsigned long nextDsl = 0, nextWx = 0, nextQuote[2] = {0, 0}, nextDep[MAX_STOPS] = {0, 0, 0};

long xmlLong(const String &s, const char *tag) {
  String open = String("<") + tag + ">";
  int i = s.indexOf(open);
  return i < 0 ? -1 : s.substring(i + open.length()).toInt();
}

// FRITZ!Box UPnP (IGD) call without login. Returns the response body, or "" with err set.
String soap(const char *control, const char *service, const char *action, String &err) {
  WiFiClient c;
  HTTPClient h;
  String host = cfg.router.length() ? cfg.router : WiFi.gatewayIP().toString();
  h.setTimeout(5000);
  if (!h.begin(c, "http://" + host + ":49000/igdupnp/control/" + control)) { err = "Adresse ungültig"; return ""; }
  h.addHeader("Content-Type", "text/xml; charset=\"utf-8\"");
  h.addHeader("SoapAction", String(service) + "#" + action);
  int code = h.POST(String(F("<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                             "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:")) +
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
    c.setTimeout(1500);
    unsigned long t0 = micros();
    if (c.connect(IPAddress(1, 1, 1, 1), 80)) {
      int ms = (micros() - t0 + 500) / 1000;
      if (best < 0 || ms < best) best = ms;
    }
    c.stop();
    yield();
  }
  return best;
}

bool fetchNet() {
  int ms = measureLatency();
  net.ms = ms;
  if (ms >= 0) {
    if (net.n == 40) { memmove(net.hist, net.hist + 1, 39 * sizeof net.hist[0]); net.n--; }
    net.hist[net.n++] = ms;
  }
  String err, r = soap("WANIPConn1", "urn:schemas-upnp-org:service:WANIPConnection:1", "GetStatusInfo", err);
  if (!r.length()) { net.err = err; net.has = ms >= 0; if (net.has) net.okMs = millis(); return false; }
  bool online = r.indexOf("<NewConnectionStatus>Connected<") >= 0;
  long up = xmlLong(r, "NewUptime");
  time_t now = clockValid() ? time(nullptr) : 0;
  if (now) {
    if (online && up >= 0) {
      time_t since = now - up;
      // a new connection start means an interruption; remember when it began if JADE saw the outage
      if (!net.online) { net.lastOut = net.since; net.lastOutSecs = since - net.since; }
      else if (net.since && since > net.since + 120) { net.lastOut = since; net.lastOutSecs = -1; }
      net.since = since;
    } else if (!online && net.online) net.since = now;  // outage starts now
  }
  net.online = online;
  net.has = true; net.okMs = millis(); net.err = "";
  return true;
}

// Top world news: tagesschau "Ausland" RSS, read as a stream; stops after the first NEWS_N items.
void typographyToLatin1(String &t) {  // the OLED fonts only cover Latin-1
  const char *const from[] = {"„", "“", "”", "‚", "‘", "’", "–", "—", "…", "\xC2\xA0", "&quot;", "&amp;", "&apos;", "&#39;", "&lt;", "&gt;"};
  const char *const to[] = {"\"", "\"", "\"", "'", "'", "'", "-", "-", "...", " ", "\"", "&", "'", "'", "<", ">"};
  for (unsigned k = 0; k < sizeof from / sizeof from[0]; k++) t.replace(from[k], to[k]);
  t.trim();
}

bool fetchNews() {
  std::unique_ptr<BearSSL::WiFiClientSecure> c(tlsClient());
  HTTPClient h;
  h.useHTTP10(true);
  h.setTimeout(10000);
  h.setUserAgent("JADE/2 (+https://github.com/AndiCologne/JADE)");
  if (!h.begin(*c, NEWS_URL)) { news.err = "Adresse ungültig"; return false; }
  int code = h.GET();
  if (code != 200) { news.err = "HTTP " + String(code); h.end(); return false; }
  WiFiClient *st = h.getStreamPtr();
  String title[NEWS_N], tm[NEWS_N], tag, buf;
  int n = 0, capture = 0;  // 1 = title, 2 = pubDate
  bool inItem = false, inTag = false;
  unsigned long deadline = millis() + 15000;
  uint8_t b[128];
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
          else if (tag == "/title" && capture == 1) { title[n] = buf; capture = 0; }
          else if (tag == "/pubDate" && capture == 2) { int k = buf.indexOf(':'); if (k >= 2) tm[n] = buf.substring(k - 2, k + 3); capture = 0; }
        } else if (tag.length() < 12) tag += ch;
      } else if (ch == '<') { inTag = true; tag = ""; }
      else if (capture && buf.length() < 240) buf += ch;
    }
  }
  h.end();
  if (n == 0) { news.err = "Keine Meldungen"; return false; }
  for (int k = 0; k < n; k++) { typographyToLatin1(title[k]); news.title[k] = title[k]; news.time[k] = tm[k]; }
  news.n = n; news.has = true; news.okMs = millis(); news.err = "";
  return true;
}

bool fetchDsl() {
  String r = soap("WANCommonIFC1", "urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1", "GetCommonLinkProperties", dsl.err);
  if (!r.length()) return false;
  long down = xmlLong(r, "NewLayer1DownstreamMaxBitRate"), up = xmlLong(r, "NewLayer1UpstreamMaxBitRate");
  if (down <= 0 || up <= 0) { dsl.err = "keine Werte"; return false; }
  dsl.down = down / 1e6; dsl.up = up / 1e6; dsl.has = true; dsl.okMs = millis(); dsl.err = "";
  return true;
}

bool fetchWeather() {
  WiFiClient c;
  HTTPClient h;
  h.setTimeout(8000);
  h.useHTTP10(true);
  String url = "http://api.open-meteo.com/v1/forecast?latitude=" + String(cfg.lat, 4) + "&longitude=" + String(cfg.lon, 4) +
               "&current=temperature_2m,weather_code,is_day"
               "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
               "&minutely_15=precipitation&forecast_minutely_15=96&forecast_days=3&timezone=Europe%2FBerlin&timeformat=unixtime";
  if (!h.begin(c, url)) { wx.err = "Adresse ungültig"; return false; }
  int code = h.GET();
  if (code != 200) { wx.err = "HTTP " + String(code); h.end(); return false; }
  JsonDocument f;
  f["current"]["temperature_2m"] = true; f["current"]["weather_code"] = true; f["current"]["is_day"] = true;
  f["daily"]["time"] = true; f["daily"]["weather_code"] = true; f["daily"]["temperature_2m_max"] = true;
  f["daily"]["temperature_2m_min"] = true; f["daily"]["precipitation_probability_max"] = true;
  f["minutely_15"]["time"] = true; f["minutely_15"]["precipitation"] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream(), DeserializationOption::Filter(f));
  h.end();
  if (e || d["current"]["temperature_2m"].isNull()) { wx.err = "Antwort unlesbar"; return false; }
  wx.temp = d["current"]["temperature_2m"];
  wx.code = d["current"]["weather_code"] | 0;
  wx.isDay = (d["current"]["is_day"] | 1) == 1;
  for (int i = 0; i < 3; i++) {
    wx.dayT[i] = d["daily"]["time"][i] | 0L;
    wx.dayCode[i] = d["daily"]["weather_code"][i] | 0;
    wx.dayHi[i] = d["daily"]["temperature_2m_max"][i] | 0.0f;
    wx.dayLo[i] = d["daily"]["temperature_2m_min"][i] | 0.0f;
    wx.dayPop[i] = d["daily"]["precipitation_probability_max"][i] | 0;
  }
  JsonArray pr = d["minutely_15"]["precipitation"];
  wx.rainT0 = d["minutely_15"]["time"][0] | 0L;
  wx.rainN = 0;
  for (JsonVariant v : pr) {
    if (wx.rainN >= 96) break;
    float mm = v | 0.0f;
    wx.rain[wx.rainN++] = (uint8_t)constrain(lroundf(mm * 10), 0L, 255L);
  }
  wx.has = true; wx.okMs = millis(); wx.err = "";
  return true;
}

bool fetchQuote(Quote &q) {
  std::unique_ptr<BearSSL::WiFiClientSecure> c(tlsClient());
  HTTPClient h;
  h.useHTTP10(true);
  h.setTimeout(10000);
  h.setUserAgent("Mozilla/5.0 (JADE)");
  String url = String("https://query1.finance.yahoo.com/v8/finance/chart/") + q.symbol + "?range=1d&interval=15m";
  if (!h.begin(*c, url)) { q.err = "Adresse ungültig"; return false; }
  int code = h.GET();
  if (code != 200) { q.err = "HTTP " + String(code); h.end(); return false; }
  JsonDocument f;
  f["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
  f["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;
  f["chart"]["result"][0]["indicators"]["quote"][0]["close"] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream(), DeserializationOption::Filter(f));
  h.end();
  JsonVariant r = d["chart"]["result"][0];
  double p = r["meta"]["regularMarketPrice"] | 0.0, prev = r["meta"]["chartPreviousClose"] | 0.0;
  if (e || p <= 0 || prev <= 0) { q.err = "Antwort unlesbar"; return false; }
  JsonArray cl = r["indicators"]["quote"][0]["close"];
  float tmp[100]; int n = 0;
  for (JsonVariant v : cl) { if (!v.isNull() && n < 100) tmp[n++] = v.as<float>(); }
  int start = n > 40 ? n - 40 : 0;
  q.n = 0;
  for (int i = start; i < n; i++) q.pts[q.n++] = tmp[i];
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

// "2026-11-29T16:09:00Z" -> Unix time
time_t parseIsoUtc(const char *s) {
  int Y, M, D, h, m, sec = 0;
  if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &sec) < 5) return 0;
  return (time_t)daysFromCivil(Y, M, D) * 86400 + h * 3600 + m * 60 + sec;
}

long today() {
  time_t t = time(nullptr);
  struct tm *l = localtime(&t);
  return daysFromCivil(l->tm_year + 1900, l->tm_mon + 1, l->tm_mday);
}

// Collection calendar of the Abfallwirtschaftsbetriebe Köln (same data as the calendar on awbkoeln.de).
// Plain HTTP is offered by the server, so no TLS memory is needed. Asks for this and the next two months.
bool fetchWaste() {
  if (!clockValid()) { waste.err = "Uhrzeit fehlt"; return false; }
  time_t t = time(nullptr);
  struct tm *l = localtime(&t);
  int y0 = l->tm_year + 1900, m0 = l->tm_mon + 1, m1 = (m0 + 1) % 12 + 1, y1 = m1 < m0 ? y0 + 1 : y0;
  WiFiClient c;
  HTTPClient h;
  h.setTimeout(8000);
  h.useHTTP10(true);
  String url = "http://www.awbkoeln.de/api/calendar?building_number=" + urlEncode(cfg.wNo) + "&building_number_addition=" + urlEncode(cfg.wAdd) +
               "&street_code=" + urlEncode(cfg.wStreet) + "&start_year=" + y0 + "&end_year=" + y1 + "&start_month=" + m0 + "&end_month=" + m1 + "&form=json";
  if (!h.begin(c, url)) { waste.err = "Adresse ungültig"; return false; }
  int code = h.GET();
  if (code != 200) { waste.err = "HTTP " + String(code); h.end(); return false; }
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream());
  h.end();
  if (e || !d["data"].is<JsonArray>()) { waste.err = "Antwort unlesbar"; return false; }
  long now = today();
  for (int k = 0; k < WASTE_N; k++) waste.day[k][0] = waste.day[k][1] = 0;
  for (JsonObject o : d["data"].as<JsonArray>()) {
    long day = daysFromCivil(o["year"] | 0, o["month"] | 0, o["day"] | 0);
    if (day < now) continue;
    for (int k = 0; k < WASTE_N; k++) {
      if (strcmp(o["type"] | "", WASTE_TYPE[k])) continue;
      long *n = waste.day[k];  // keep the two earliest
      if (!n[0] || day < n[0]) { n[1] = n[0]; n[0] = day; }
      else if (day != n[0] && (!n[1] || day < n[1])) n[1] = day;
    }
  }
  waste.has = true; waste.okMs = millis(); waste.err = "";
  return true;
}

long nextCollection(int k) {  // 0 = none known
  long now = today();
  for (int i = 0; i < 2; i++) if (waste.day[k][i] >= now) return waste.day[k][i];
  return 0;
}

// "Heute", "Morgen" or "Fr 4.12."
String collectionText(long day) {
  if (!day) return "–";
  long diff = day - today();
  if (diff == 0) return "Heute";
  if (diff == 1) return "Morgen";
  time_t t = (time_t)day * 86400 + 12 * 3600;
  struct tm *g = gmtime(&t);
  return String(WDAY[g->tm_wday]) + " " + g->tm_mday + "." + (g->tm_mon + 1) + ".";
}

String urlEncode(const String &s) {
  String o;
  for (char ch : s) {
    if (isalnum((unsigned char)ch) || strchr("-_.~:", ch)) o += ch;
    else { char b[4]; snprintf(b, sizeof b, "%%%02X", (uint8_t)ch); o += b; }
  }
  return o;
}

// Live departures from Transitous (MOTIS, open data incl. real time). The stop id is a single platform,
// which fixes the direction; the line filter drops other lines that use the same platform.
bool fetchDepartures(int i) {
  Departures &D = deps[i];
  const Stop &s = cfg.stops[i];
  std::unique_ptr<BearSSL::WiFiClientSecure> c(tlsClient());
  HTTPClient h;
  h.useHTTP10(true);
  h.setTimeout(10000);
  h.setUserAgent("JADE/2 (+https://github.com/AndiCologne/JADE)");
  String url = "https://api.transitous.org/api/v1/stoptimes?stopId=" + urlEncode(s.id) + "&n=10&radius=0&exactRadius=true";
  if (!h.begin(*c, url)) { D.err = "Adresse ungültig"; return false; }
  int code = h.GET();
  if (code != 200) { D.err = "HTTP " + String(code); h.end(); return false; }
  JsonDocument f;
  f["stopTimes"][0]["place"]["departure"] = true;
  f["stopTimes"][0]["routeShortName"] = true;
  f["stopTimes"][0]["cancelled"] = true;
  f["stopTimes"][0]["tripCancelled"] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, h.getStream(), DeserializationOption::Filter(f));
  h.end();
  if (e || !d["stopTimes"].is<JsonArray>()) { D.err = "Antwort unlesbar"; return false; }
  D.n = 0;
  for (JsonObject st : d["stopTimes"].as<JsonArray>()) {
    if (st["cancelled"] | false || st["tripCancelled"] | false) continue;
    if (s.line.length() && !s.line.equalsIgnoreCase(st["routeShortName"] | "")) continue;
    time_t t = parseIsoUtc(st["place"]["departure"] | "");
    if (!t) continue;
    int k = D.n < 4 ? D.n++ : 4;  // keep the 4 earliest, sorted
    while (k > 0 && D.t[k - 1] > t) { if (k < 4) D.t[k] = D.t[k - 1]; k--; }
    if (k < 4) D.t[k] = t;
  }
  D.has = true; D.okMs = millis(); D.err = "";
  return true;
}

// clock times of the next two departures of stop i, e.g. "17:12  17:27"; "–" if none known
String depText(int i, const char *sep = "  ") {
  if (!deps[i].has || !clockValid()) return "–";
  time_t now = time(nullptr);
  String s;
  int n = 0;
  for (int k = 0; k < deps[i].n && n < 2; k++) {
    if (deps[i].t[k] < now - 30) continue;  // already gone
    if (n++) s += sep;
    s += hhmm(deps[i].t[k]);
  }
  return n ? s : String("–");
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
bool clockValid() { return time(nullptr) > 1700000000; }
String hhmm(time_t t) { char b[6]; strftime(b, sizeof b, "%H:%M", localtime(&t)); return b; }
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

// rain state: -1 no data, 0 dry for the forecast window, 1 rain starts at `at`, 2 raining (ends at `at`, or at = 0 if not in window)
int rainState(time_t &at) {
  at = 0;
  if (!wx.has || wx.rainN == 0 || !clockValid()) return -1;
  time_t now = time(nullptr);
  long cur = (now - wx.rainT0) / 900;
  if (cur < 0) cur = 0;
  if (cur >= wx.rainN) return -1;
  if (wx.rain[cur] >= 1) {
    for (int i = cur + 1; i < wx.rainN; i++) if (wx.rain[i] == 0) { at = wx.rainT0 + i * 900L; return 2; }
    return 2;
  }
  for (int i = cur + 1; i < wx.rainN; i++) if (wx.rain[i] >= 1) { at = wx.rainT0 + i * 900L; return 1; }
  return 0;
}

// ---------------- drawing helpers ----------------
int sc(float v, float s) { return (int)lroundf(v * s); }

void textCenter(const String &s, int cx, int y) { oled.drawUTF8(cx - oled.getUTF8Width(s.c_str()) / 2, y, s.c_str()); }
void textRight(const String &s, int rx, int y) { oled.drawUTF8(rx - oled.getUTF8Width(s.c_str()), y, s.c_str()); }

void header(const String &title) {
  oled.setFont(u8g2_font_helvB08_tf);
  oled.drawUTF8(0, 9, title.c_str());
  oled.setFont(u8g2_font_helvR08_tf);
  textRight(clockValid() ? hhmm(time(nullptr)) : String("--:--"), 128, 9);
}

void noData(const String &err) {
  oled.setFont(u8g2_font_helvB10_tf);
  textCenter("Keine Daten", 64, 36);
  oled.setFont(u8g2_font_helvR08_tf);
  textCenter(err.length() ? err : String("wird geladen …"), 64, 52);
}

// SF-Symbols-like weather glyphs, base grid 16 x 16, scaled by s
void cloud(int x, int y, float s, int pad) {
  oled.drawDisc(x + sc(4, s), y + sc(7, s), sc(3, s) + pad);
  oled.drawDisc(x + sc(8.5, s), y + sc(4.5, s), sc(4.5, s) + pad);
  oled.drawDisc(x + sc(12, s), y + sc(7, s), sc(3, s) + pad);
  oled.drawBox(x + sc(4, s), y + sc(7, s) - pad, sc(8, s) + 1, sc(3, s) + 1 + 2 * pad);
}

void sun(int cx, int cy, float s) {
  int r = sc(2.6, s);
  oled.drawDisc(cx, cy, r);
  for (int k = 0; k < 8; k++) {
    float a = k * PI / 4, c = cosf(a), n = sinf(a);
    float r1 = r + sc(1.6, s) + 0.5f, r2 = r1 + sc(1.8, s);
    oled.drawLine(cx + lroundf(c * r1), cy + lroundf(n * r1), cx + lroundf(c * r2), cy + lroundf(n * r2));
  }
}

void moon(int cx, int cy, float s) {
  int r = sc(4.5, s);
  oled.drawDisc(cx, cy, r);
  oled.setDrawColor(0);
  oled.drawDisc(cx + sc(2.5, s), cy - sc(2, s), r);
  oled.setDrawColor(1);
}

void weatherIcon(int x, int y, float s, int code, bool day) {
  bool precip = (code >= 51 && code <= 67) || (code >= 80 && code <= 82);
  bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
  bool storm = code >= 95, fog = code == 45 || code == 48;
  if (code <= 1) {  // clear / mostly clear
    if (day) sun(x + sc(8, s), y + sc(8, s), s); else moon(x + sc(8, s), y + sc(8, s), s);
    return;
  }
  if (code == 2) {  // sun behind cloud
    if (day) sun(x + sc(5.5, s), y + sc(5, s), s * 0.8f); else moon(x + sc(6, s), y + sc(5, s), s * 0.75f);
    oled.setDrawColor(0); cloud(x + sc(2, s), y + sc(4, s), s * 0.85f, 1); oled.setDrawColor(1);
    cloud(x + sc(2, s), y + sc(4, s), s * 0.85f, 0);
    return;
  }
  if (code == 3) { cloud(x, y + sc(3, s), s, 0); return; }
  cloud(x, y, s, 0);  // cloud on top, phenomenon below
  int y0 = y + sc(12, s), y1 = y + sc(15.5, s);
  if (fog) {
    oled.drawHLine(x + sc(2, s), y0, sc(12, s));
    oled.drawHLine(x + sc(4, s), y1, sc(10, s));
  } else if (snow) {
    for (int i = 0; i < 3; i++) oled.drawDisc(x + sc(4 + 4 * i, s), y + sc(i % 2 ? 14.5 : 13, s), max(1, sc(0.9, s)));
  } else if (storm) {
    int bx = x + sc(8, s);
    oled.drawTriangle(bx + sc(1, s), y + sc(10, s), bx - sc(2.5, s), y + sc(14, s), bx + sc(0.5, s), y + sc(14, s));
    oled.drawTriangle(bx + sc(1.5, s), y + sc(13, s), bx - sc(0.5, s), y + sc(13, s), bx - sc(1.5, s), y + sc(17, s));
  } else if (precip) {
    for (int i = 0; i < 3; i++) {
      int lx = x + sc(4.5 + 4 * i, s);
      oled.drawLine(lx, y0, lx - sc(1.5, s), y1);
      if (s > 1.4f) oled.drawLine(lx + 1, y0, lx + 1 - sc(1.5, s), y1);
    }
  }
}

void arrowGlyph(int x, int base, bool up) {  // 9 x 11 px arrow, like SF "arrow.up"
  int top = base - 11;
  if (up) { oled.drawTriangle(x, top + 5, x + 9, top + 5, x + 4, top); oled.drawBox(x + 3, top + 5, 3, 6); }
  else { oled.drawTriangle(x, base - 6, x + 9, base - 6, x + 4, base - 1); oled.drawBox(x + 3, top, 3, 6); }
}

void drop(int x, int y) {  // 5 x 7 px raindrop
  oled.drawTriangle(x + 2, y, x, y + 4, x + 5, y + 4);
  oled.drawDisc(x + 2, y + 4, 2);
}

// ---------------- pages ----------------
void rateRow(int base, bool up, float mbit) {
  arrowGlyph(0, base, up);
  oled.setFont(u8g2_font_helvB18_tf);
  String v = fmtNum(mbit, 1, false);
  oled.drawUTF8(15, base, v.c_str());
  int w = oled.getUTF8Width(v.c_str());
  oled.setFont(u8g2_font_helvR08_tf);
  oled.drawUTF8(15 + w + 4, base, "Mbit/s");
}

void pageDsl() {
  header("DSL-Leitung");
  if (!dsl.has) return noData(dsl.err);
  rateRow(36, false, dsl.down);
  rateRow(61, true, dsl.up);
}

void pageNow() {
  header(cfg.place);
  if (!wx.has) return noData(wx.err);
  oled.setFont(u8g2_font_helvB24_tf);
  oled.drawUTF8(0, 44, deg(wx.temp).c_str());
  weatherIcon(96, 16, 1.9f, wx.code, wx.isDay);
  oled.setFont(u8g2_font_helvR08_tf);
  oled.drawUTF8(0, 62, weatherText(wx.code));
  textRight("H " + deg(wx.dayHi[0]) + "  T " + deg(wx.dayLo[0]), 128, 62);
}

void pageDays() {
  header("Vorhersage");
  if (!wx.has) return noData(wx.err);
  for (int i = 0; i < 3; i++) {
    int cx = 21 + i * 43;
    String label = i == 0 ? String("Heute") : String(WDAY[localtime(&wx.dayT[i])->tm_wday]);
    oled.setFont(u8g2_font_helvB08_tf);
    textCenter(label, cx, 22);
    weatherIcon(cx - 8, 26, 1.0f, wx.dayCode[i], true);
    String hi = deg(wx.dayHi[i]), lo = deg(wx.dayLo[i]);
    oled.setFont(u8g2_font_helvB08_tf);
    int wh = oled.getUTF8Width(hi.c_str());
    oled.setFont(u8g2_font_helvR08_tf);
    int wl = oled.getUTF8Width(lo.c_str());
    int x = cx - (wh + 4 + wl) / 2;
    oled.setFont(u8g2_font_helvB08_tf); oled.drawUTF8(x, 53, hi.c_str());
    oled.setFont(u8g2_font_helvR08_tf); oled.drawUTF8(x + wh + 4, 53, lo.c_str());
    if (wx.dayPop[i] >= 10) {
      String p = String(wx.dayPop[i]) + "%";
      int w = oled.getUTF8Width(p.c_str()), px = cx - (w + 8) / 2;
      drop(px, 56);
      oled.drawUTF8(px + 8, 63, p.c_str());
    }
  }
}

void pageRain() {
  header("Regen");
  time_t at;
  int st = rainState(at);
  if (st < 0) return noData(wx.err);
  oled.setFont(u8g2_font_helvR08_tf);
  if (st == 0) {
    oled.setFont(u8g2_font_helvB18_tf);
    oled.drawUTF8(0, 38, "Trocken");
    oled.setFont(u8g2_font_helvR08_tf);
    oled.drawUTF8(0, 52, "Kein Regen in den");
    oled.drawUTF8(0, 63, "nächsten 24 Stunden");
    weatherIcon(97, 18, 1.8f, wx.code <= 2 ? wx.code : 3, wx.isDay);
    return;
  }
  if (st == 2 && at == 0) {
    oled.setFont(u8g2_font_helvB18_tf);
    oled.drawUTF8(0, 38, "Es regnet");
    oled.setFont(u8g2_font_helvR08_tf);
    oled.drawUTF8(0, 52, "Kein Ende in den");
    oled.drawUTF8(0, 63, "nächsten 24 Stunden");
    return;
  }
  oled.drawUTF8(0, 24, st == 1 ? "Regen erwartet in" : "Regen hört auf in");
  String d = duration(at - time(nullptr));
  oled.setFont(u8g2_font_helvB24_tf);
  oled.drawUTF8(0, 52, d.c_str());
  int w = oled.getUTF8Width(d.c_str());
  oled.setFont(u8g2_font_helvR08_tf);
  oled.drawUTF8(w + 4, 52, "Std.");
  oled.drawUTF8(0, 63, ("ca. " + hhmm(at) + " Uhr").c_str());
  weatherIcon(97, 20, 1.8f, st == 1 ? 61 : 2, true);
}

void pageDep() {
  if (cfg.depTitle.length()) {  // operator name as an inverted logo badge
    oled.setFont(u8g2_font_helvB08_tf);
    int w = oled.getUTF8Width(cfg.depTitle.c_str()) + 8;
    oled.drawRBox(0, 0, w, 11, 2);
    oled.setDrawColor(0);
    oled.drawUTF8(4, 9, cfg.depTitle.c_str());
    oled.setDrawColor(1);
    oled.setFont(u8g2_font_helvR08_tf);
    textRight(clockValid() ? hhmm(time(nullptr)) : String("--:--"), 128, 9);
  } else header("Abfahrten");
  if (cfg.nStops == 0) {
    oled.setFont(u8g2_font_helvB10_tf);
    textCenter("Keine Haltestelle", 64, 36);
    oled.setFont(u8g2_font_helvR08_tf);
    textCenter("in jade.local einrichten", 64, 52);
    return;
  }
  bool any = false;
  for (int i = 0; i < cfg.nStops; i++) any |= deps[i].has;
  if (!any) return noData(deps[0].err);
  int gap = cfg.nStops <= 2 ? 24 : 18, top = cfg.nStops <= 2 ? 32 : 26;
  for (int i = 0; i < cfg.nStops; i++) {
    int base = top + i * gap;
    const Stop &s = cfg.stops[i];
    // line badge, inverted like the line pictograms at the stop
    oled.setFont(u8g2_font_helvB08_tf);
    String ln = s.line.length() ? s.line : String("?");
    int bw = max(17, (int)oled.getUTF8Width(ln.c_str()) + 6);
    oled.drawRBox(0, base - 10, bw, 12, 2);
    oled.setDrawColor(0);
    textCenter(ln, bw / 2, base);
    oled.setDrawColor(1);
    // next two departure times, right aligned
    String t = deps[i].has ? depText(i) : String("?");
    int tw = oled.getUTF8Width(t.c_str());
    oled.drawUTF8(128 - tw, base, t.c_str());
    // stop name, abbreviated with a period if it does not fit (the font has no ellipsis)
    oled.setFont(u8g2_font_helvR08_tf);
    String nm = s.name;
    int room = 128 - tw - 5 - (bw + 4);
    if (oled.getUTF8Width(nm.c_str()) > room) {
      while (nm.length() > 1 && oled.getUTF8Width((nm + ".").c_str()) > room) {
        int cut = nm.length() - 1;
        while (cut > 0 && (nm[cut] & 0xC0) == 0x80) cut--;  // keep UTF-8 sequences whole
        nm = nm.substring(0, cut);
        nm.trim();
      }
      if (!nm.endsWith(".")) nm += ".";
    }
    oled.drawUTF8(bw + 4, base, nm.c_str());
  }
}

void binGlyph(int x, int base) {  // 9 x 11 px waste bin
  int top = base - 11;
  oled.drawBox(x + 3, top, 3, 1);       // handle
  oled.drawBox(x, top + 1, 9, 2);       // lid
  oled.drawFrame(x + 1, top + 3, 7, 8); // body
  oled.drawVLine(x + 3, top + 5, 4);
  oled.drawVLine(x + 5, top + 5, 4);
}

void pageWaste() {
  header("Müllabfuhr");
  if (!cfg.wStreet.length()) {
    oled.setFont(u8g2_font_helvB10_tf);
    textCenter("Keine Adresse", 64, 36);
    oled.setFont(u8g2_font_helvR08_tf);
    textCenter("in jade.local einrichten", 64, 52);
    return;
  }
  if (!waste.has) return noData(waste.err);
  for (int k = 0; k < WASTE_N; k++) {
    int base = 27 + k * 18;
    binGlyph(0, base);
    oled.setFont(u8g2_font_helvR08_tf);
    oled.drawUTF8(14, base - 1, WASTE_NAME[k]);
    long day = nextCollection(k);
    String t = collectionText(day);
    oled.setFont(u8g2_font_helvB08_tf);
    int w = oled.getUTF8Width(t.c_str());
    if (day && day - today() <= 1) {  // today / tomorrow: inverted pill as a reminder
      oled.drawRBox(128 - w - 8, base - 11, w + 8, 13, 3);
      oled.setDrawColor(0);
      oled.drawUTF8(128 - w - 4, base - 1, t.c_str());
      oled.setDrawColor(1);
    } else oled.drawUTF8(128 - w, base - 1, t.c_str());
  }
}

// "Heute 04:46", "Gestern 22:10", "Fr 27.11."
String whenText(time_t t) {
  struct tm l = *localtime(&t);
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

void labelValue(int base, const char *label, const String &value) {
  oled.setFont(u8g2_font_helvR08_tf);
  oled.drawUTF8(0, base, label);
  oled.setFont(u8g2_font_helvB08_tf);
  textRight(value, 128, base);
}

void pageNet() {
  header("Internet");
  if (!net.has) return noData(net.err);
  if (!net.online) {
    oled.setFont(u8g2_font_helvB18_tf);
    oled.drawUTF8(0, 38, "Offline");
    labelValue(56, "seit", net.since ? hhmm(net.since) + " Uhr" : String("?"));
    return;
  }
  oled.setFont(u8g2_font_helvB18_tf);
  String v = net.ms >= 0 ? String(net.ms) : String("–");
  oled.drawUTF8(0, 34, v.c_str());
  int w = oled.getUTF8Width(v.c_str());
  oled.setFont(u8g2_font_helvR08_tf);
  oled.drawUTF8(w + 3, 34, "ms");
  // latency history as bars, right of the value
  if (net.n > 1) {  // last 30 measurements (15 minutes), one bar per 2 px, scale from 0
    int first = net.n > 30 ? net.n - 30 : 0, y1 = 34, hgt = 20;
    uint16_t hi = 30;
    for (int i = first; i < net.n; i++) hi = max(hi, net.hist[i]);
    for (int i = first; i < net.n; i++) {
      int x = 127 - (net.n - 1 - i) * 2;
      int bh = max(1, (int)net.hist[i] * hgt / hi);
      oled.drawVLine(x, y1 - bh + 1, bh);
    }
  }
  if (clockValid() && net.since) {
    time_t out = net.lastOut ? net.lastOut : net.since;
    labelValue(51, "Letzter Ausfall", whenText(out));
    labelValue(63, "Online seit", spanText(time(nullptr) - net.since));
  }
}

// word wrap into at most maxLines lines of width w; returns false if the text did not fit
bool wrap(const String &text, int w, int maxLines, String *lines, int &count, int (*width)(const String &) = nullptr) {
  auto W = [&](const String &t) { return width ? width(t) : (int)oled.getUTF8Width(t.c_str()); };
  count = 0;
  String line, word;
  for (unsigned i = 0; i <= text.length(); i++) {
    char ch = i < text.length() ? text[i] : ' ';
    if (ch != ' ') { word += ch; continue; }
    if (!word.length()) continue;
    String t = line.length() ? line + " " + word : word;
    if (W(t) <= w) line = t;
    else {
      if (count == maxLines - 1 || !line.length()) {  // last line: cut with "..."
        if (count < maxLines && line.length()) {
          while (line.length() && W(line + " ...") > w) {  // drop words until it fits
            int sp = line.lastIndexOf(' ');
            line = sp > 0 ? line.substring(0, sp) : String("");
          }
          lines[count++] = line + " ...";
        }
        return false;
      }
      lines[count++] = line;
      line = word;
    }
    word = "";
  }
  if (line.length() && count < maxLines) lines[count++] = line;
  return true;
}

// The crox fonts hold Cyrillic (cp1251) where Latin-1 has its accented letters, so headlines are drawn letter by
// letter: an accented letter is its base letter plus a small mark drawn here (umlaut dots, accents, tilde, ...).
static const char LAT_BASE[2][33] = {"AAAAAA?CEEEEIIIIDNOOOOOxOUUUUY??", "aaaaaa?ceeeeiiiidnooooo:ouuuuy?y"};
static const char LAT_MARK[2][33] = {"gactur zgacugacu tgactu /gacua  ", "gactur zgacugacu tgactu /gacua u"};
static const uint8_t SAFE_HIGH[] = {0xA0, 0xA7, 0xA9, 0xAB, 0xAD, 0xAE, 0xB0, 0xB1, 0xB5, 0xB6, 0xB7, 0xBB};  // same in cp1251

void drawMark(char m, int x0, int x1, int y, int top, int bot, int d) {
  if (m == 'u') {  // two dots
    int l = x0 + d, r = x1 - 2 * d + 1;
    if (r - l < 2 * d) { l = x0 - d; r = x1 + 1; }  // narrow letter (i): dots beside it
    oled.drawBox(l, bot - d + 1, d, d);
    oled.drawBox(r, bot - d + 1, d, d);
    return;
  }
  if (m == '/') {  // slashed O
    for (int o = 0; o < d; o++) oled.drawLine(x0 + o, y, x1 + o, top - 1);
    return;
  }
  const char *pat;  // rows of a small bitmap, '|' separated, scaled by d
  switch (m) {
    case 'a': pat = ".#|#."; break;    // acute
    case 'g': pat = "#.|.#"; break;    // grave
    case 'c': pat = ".#.|#.#"; break;  // circumflex
    case 't': pat = ".#.#|#.#."; break;  // tilde
    case 'r': pat = ".#.|#.#|.#."; break;  // ring
    case 'z': pat = ".#|#."; break;    // cedilla, below the baseline
    default: return;
  }
  int pw = strchr(pat, '|') - pat, ph = 1;
  for (const char *c = pat; *c; c++) ph += *c == '|';
  int lx = x0 + (x1 - x0 + 1 - pw * d) / 2, ty = m == 'z' ? y + 1 : bot - ph * d + 1;
  for (int i = 0, row = 0, col = 0; pat[i]; i++) {
    if (pat[i] == '|') { row++; col = 0; continue; }
    if (pat[i] == '#') oled.drawBox(lx + col * d, ty + row * d, d, d);
    col++;
  }
}

// draws (or with draw=false only measures) UTF-8 text in the current crox font; xh = its x-height
int croxText(int x, int y, const String &s, int xh, bool draw) {
  u8g2_t *u = oled.getU8g2();
  int asc = oled.getAscent(), d = asc >= 14 ? 2 : 1, x0 = x;
  for (unsigned i = 0; i < s.length();) {
    uint16_t cp = (uint8_t)s[i++];
    if (cp >= 0xC0 && cp < 0xE0 && i < s.length()) cp = ((cp & 0x1F) << 6) | ((uint8_t)s[i++] & 0x3F);
    else if (cp >= 0x80) {  // beyond Latin-1 (or broken UTF-8)
      while (i < s.length() && ((uint8_t)s[i] & 0xC0) == 0x80) i++;
      cp = '?';
    }
    char base[3] = {(char)cp, 0, 0}, mark = ' ';
    if (cp >= 0xC0 && cp <= 0xFF) {
      int lo = cp >= 0xE0, k = (cp - 0xC0) & 31;
      mark = LAT_MARK[lo][k];
      switch (cp) {
        case 0xC6: strcpy(base, "AE"); break;
        case 0xE6: strcpy(base, "ae"); break;
        case 0xDE: strcpy(base, "Th"); break;
        case 0xFE: strcpy(base, "th"); break;
        case 0xDF: strcpy(base, "ss"); break;
        default: base[0] = LAT_BASE[lo][k];
      }
    } else if (cp >= 0x80 && !memchr(SAFE_HIGH, cp, sizeof SAFE_HIGH)) base[0] = '?';
    for (char *b = base; *b; b++) {
      uint8_t g = *b;
      int dx = u8g2_GetGlyphWidth(u, g);  // also sets the glyph's x offset and ink width
      if (draw) {
        int gx0 = x + u->glyph_x_offset, gx1 = gx0 + u->font_decode.glyph_width - 1;
        oled.drawGlyph(x, y, g);
        if (b == base && mark != ' ') {
          bool low = g >= 'a' && g <= 'z';
          int top = y - (low ? xh : asc), bot = top - 1 - (low ? d : 1);
          if (g == 'i') {  // drop the i's own dot under the mark
            oled.setDrawColor(0);
            oled.drawBox(gx0, y - asc, gx1 - gx0 + 1, asc - xh);
            oled.setDrawColor(1);
          }
          drawMark(mark, gx0, gx1, y, top, bot, d);
        }
      }
      x += dx;
    }
  }
  return x - x0;
}
int croxWidth(const String &s) { return croxText(0, 0, s, 0, false); }

void pageNews(int k) {
  oled.setFont(u8g2_font_helvB08_tf);
  oled.drawUTF8(0, 9, "Welt");
  oled.setFont(u8g2_font_helvR08_tf);
  String right = String(k + 1) + "/" + NEWS_N + (k < news.n && news.time[k].length() ? "  " + news.time[k] : String(""));
  textRight(right, 128, 9);
  if (!news.has || k >= news.n) return noData(news.err);
  // Fill the space below the header: the largest font in which the whole headline fits (crox, a narrow sans
  // with five sizes; tested against the full feed), extra height spread as line spacing, block centred.
  static const uint8_t *const FONTS[] = {u8g2_font_crox5h_tf, u8g2_font_crox4h_tf, u8g2_font_crox3h_tf,
                                         u8g2_font_crox2h_tf, u8g2_font_crox1h_tf};
  static const uint8_t XH[] = {12, 10, 9, 7, 6};  // x-heights, for placing accents
  const int NF = sizeof FONTS / sizeof FONTS[0], TOP = 13, BOTTOM = 64;  // text area below the header
  String lines[6];
  int n = 0, asc = 0, desc = 0, lh = 0, xh = 0;
  for (int f = 0; f < NF; f++) {
    xh = XH[f];
    oled.setFont(FONTS[f]);
    asc = oled.getAscent(); desc = oled.getDescent();  // descent is negative
    lh = asc - desc + 2;                                // 2 px: room for umlaut dots
    int maxLines = min(6, (BOTTOM - TOP + 2) / lh);
    if (maxLines < 1) continue;
    if (wrap(news.title[k], 128, maxLines, lines, n, croxWidth) || f == NF - 1) break;  // smallest font: cut with "..."
  }
  int block = (n - 1) * lh + asc - desc, spare = BOTTOM - TOP - block;
  if (n > 1 && spare > 0) { int add = min(spare / (n - 1), lh / 3); lh += add; spare -= add * (n - 1); }
  int y = TOP + max(0, spare / 2) + asc;
  for (int i = 0; i < n; i++, y += lh) croxText(0, y, lines[i], xh, true);
}

// ---- clock and sun ----
int isoWeek(const struct tm &t) {
  auto len = [](int y) { return (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365; };
  int y = t.tm_year + 1900, thu = t.tm_yday - (t.tm_wday + 6) % 7 + 3;  // day of year of this week's Thursday
  if (thu < 0) thu += len(y - 1);
  else if (thu >= len(y)) thu -= len(y);
  return thu / 7 + 1;
}

// Sunrise and sunset (Unix time) for a local date given as days since 1970, sunrise equation with refraction
// (solar altitude -0.833 deg); about a minute off at most. Returns false on polar day or night.
bool sunTimes(long day, float lat, float lon, time_t &rise, time_t &set) {
  const double R = PI / 180;
  double j = day - 10957 + 0.0008 - lon / 360.0;  // mean solar noon, days since J2000
  double m = fmod(357.5291 + 0.98560028 * j, 360) * R;
  double c = 1.9148 * sin(m) + 0.02 * sin(2 * m) + 0.0003 * sin(3 * m);
  double l = fmod(m / R + c + 180 + 102.9372, 360) * R;
  double transit = j + 0.0053 * sin(m) - 0.0069 * sin(2 * l);
  double dec = asin(sin(l) * sin(23.4397 * R)), ph = lat * R;
  double cw = (sin(-0.833 * R) - sin(ph) * sin(dec)) / (cos(ph) * cos(dec));
  if (cw < -1 || cw > 1) return false;
  double w = acos(cw) / R / 360;
  rise = (time_t)llround((transit - w + 10957.5) * 86400);  // J2000 noon = 10957.5 days after 1970
  set = (time_t)llround((transit + w + 10957.5) * 86400);
  return true;
}

void pageClock() {
  if (!clockValid()) {
    oled.setFont(u8g2_font_helvB10_tf);
    textCenter("Uhrzeit", 64, 30);
    oled.setFont(u8g2_font_helvR08_tf);
    textCenter("wird geladen …", 64, 46);
    return;
  }
  time_t now = time(nullptr);
  struct tm l = *localtime(&now);
  char hm[6], ss[3];
  strftime(hm, sizeof hm, "%H:%M", &l);
  strftime(ss, sizeof ss, "%S", &l);
  oled.setFont(u8g2_font_logisoso30_tn);
  int w1 = oled.getStrWidth(hm);
  oled.setFont(u8g2_font_helvB10_tf);
  int w2 = oled.getStrWidth(ss), x = (128 - w1 - 3 - w2) / 2;
  oled.setFont(u8g2_font_logisoso30_tn);
  oled.drawStr(x, 32, hm);
  oled.setFont(u8g2_font_helvB10_tf);
  oled.drawStr(x + w1 + 3, 32, ss);  // seconds, small, on the baseline
  String date = String(WDAY_LONG[l.tm_wday]) + ", " + l.tm_mday + ". " + MONTH[l.tm_mon];
  if (oled.getUTF8Width(date.c_str()) > 128) date = String(WDAY[l.tm_wday]) + ", " + l.tm_mday + ". " + MONTH[l.tm_mon];
  if (oled.getUTF8Width(date.c_str()) > 128) oled.setFont(u8g2_font_helvR10_tf);  // "Do, 30. September"
  textCenter(date, 64, 49);
  oled.setFont(u8g2_font_helvR08_tf);
  textCenter(String(l.tm_year + 1900) + "  ·  Kalenderwoche " + isoWeek(l), 64, 63);
}

void triangle(int x, int top, bool up) {  // 9 x 5 px arrow head
  if (up) oled.drawTriangle(x, top + 5, x + 9, top + 5, x + 4, top);
  else oled.drawTriangle(x, top, x + 9, top, x + 4, top + 5);
}

void pageSun() {
  header("Sonne");
  time_t now = time(nullptr), rise, set;
  if (!clockValid()) return noData("");
  long d = today();
  if (!sunTimes(d, cfg.lat, cfg.lon, rise, set)) return noData("Polartag oder -nacht");
  bool tomorrow = now > set;  // after sunset: tomorrow's times
  if (tomorrow && !sunTimes(d + 1, cfg.lat, cfg.lon, rise, set)) return noData("Polartag oder -nacht");
  // day arc over the horizon, sun at its current position
  const int cx = 64, hy = 38, rx = 50, ry = 22;
  oled.drawHLine(0, hy, 128);
  for (int a = 0; a <= 180; a += 6) {
    float r = a * PI / 180;
    oled.drawPixel(cx - lroundf(rx * cos(r)), hy - lroundf(ry * sin(r)));
  }
  if (!tomorrow && now >= rise) {
    float f = float(now - rise) / float(set - rise), r = f * PI;
    int sx = cx - lroundf(rx * cos(r)), sy = hy - lroundf(ry * sin(r));
    oled.setDrawColor(0);
    oled.drawDisc(sx, sy, 7);
    oled.setDrawColor(1);
    oled.drawDisc(sx, sy, 4);
    for (int k = 0; k < 8; k++) {  // short rays
      float q = k * PI / 4;
      oled.drawPixel(sx + lroundf(6 * cos(q)), sy + lroundf(6 * sin(q)));
    }
    oled.drawHLine(0, hy, 128);  // keep the horizon on top of the cleared ring
  }
  oled.setFont(u8g2_font_helvB12_tf);
  String r1 = hhmm(rise), s1 = hhmm(set);
  triangle(0, 44, true);
  oled.drawUTF8(12, 53, r1.c_str());
  int ws = oled.getUTF8Width(s1.c_str());
  oled.drawUTF8(128 - ws, 53, s1.c_str());
  triangle(128 - ws - 12, 45, false);
  oled.setFont(u8g2_font_helvR08_tf);
  String foot;
  if (tomorrow) foot = "Morgen " + duration(set - rise) + " Std. hell";
  else if (now < rise) foot = "Heute " + duration(set - rise) + " Std. hell";
  else foot = "Noch " + duration(set - now) + " Std. hell";
  textCenter(foot, 64, 63);
}

// QR code with the URL of this settings page (IP address, works on every phone)
QRCode qr;
String qrUrl;
uint8_t qrBuf[128];  // qrcode_getBufferSize(2) = 79 bytes
void makeQr() {
  qrUrl = "http://" + WiFi.localIP().toString() + "/";
  qrcode_initText(&qr, qrBuf, 2, ECC_LOW, qrUrl.c_str());
}

void pageQr() {
  if (!qrUrl.length()) makeQr();
  const int scale = 2, quiet = 3, size = qr.size * scale + 2 * quiet;  // 25 modules -> 56 px
  int y0 = (64 - size) / 2;
  oled.drawBox(0, y0, size, size);  // light background: phone cameras expect dark modules on light
  oled.setDrawColor(0);
  for (int y = 0; y < qr.size; y++)
    for (int x = 0; x < qr.size; x++)
      if (qrcode_getModule(&qr, x, y)) oled.drawBox(quiet + x * scale, y0 + quiet + y * scale, scale, scale);
  oled.setDrawColor(1);
  int x = size + 4;
  oled.setFont(u8g2_font_helvB08_tf);
  oled.drawUTF8(x, 12, "Einstellungen");
  oled.setFont(u8g2_font_helvR08_tf);
  oled.drawUTF8(x, 27, "QR scannen");
  oled.drawUTF8(x, 38, "oder öffnen:");
  oled.drawUTF8(x, 52, "jade.local");
  oled.drawUTF8(x, 63, WiFi.localIP().toString().c_str());
}

void sparkline(const Quote &q, int x0, int y0, int w, int h) {
  if (q.n < 2) return;
  float lo = q.prev, hi = q.prev;
  for (int i = 0; i < q.n; i++) { lo = min(lo, q.pts[i]); hi = max(hi, q.pts[i]); }
  if (hi - lo < 1e-3f) hi = lo + 1;
  auto Y = [&](float v) { return y0 + h - 1 - (int)lroundf((v - lo) / (hi - lo) * (h - 1)); };
  int yp = Y(q.prev);
  for (int x = x0; x < x0 + w; x += 3) oled.drawPixel(x, yp);  // previous close, dotted
  // the trading day spans the full width once complete; earlier in the day the line ends where trading is
  int slots = max((int)q.n, 34);
  int px = -1, py = 0;
  for (int i = 0; i < q.n; i++) {
    int x = x0 + i * (w - 1) / (slots - 1), y = Y(q.pts[i]);
    if (px >= 0) { oled.drawLine(px, py, x, y); oled.drawLine(px, py + 1, x, y + 1); }
    px = x; py = y;
  }
}

void pageQuote(const Quote &q) {
  header(q.title);
  if (!q.has) return noData(q.err);
  String v = fmtNum(q.price, 2, true);
  oled.setFont(u8g2_font_helvB18_tf);
  oled.drawUTF8(0, 35, v.c_str());
  double p = pct(q);
  String c = pctText(p);
  oled.setFont(u8g2_font_helvB08_tf);
  int w = oled.getUTF8Width(c.c_str()) + 17;
  oled.drawRBox(0, 50, w, 14, 4);  // change pill, inverted like iOS Stocks
  oled.setDrawColor(0);
  if (p >= 0) oled.drawTriangle(4, 60, 11, 60, 7, 54); else oled.drawTriangle(4, 54, 11, 54, 7, 60);
  oled.drawUTF8(14, 61, c.c_str());
  oled.setDrawColor(1);
  sparkline(q, w + 6, 42, 128 - w - 6, 22);
}

void drawPage(int i) {
  switch (i) {
    case P_DSL: pageDsl(); break;
    case P_NOW: pageNow(); break;
    case P_DAYS: pageDays(); break;
    case P_RAIN: pageRain(); break;
    case P_NET: pageNet(); break;
    case P_DEP: pageDep(); break;
    case P_NEWS1: case P_NEWS2: case P_NEWS3: pageNews(i - P_NEWS1); break;
    case P_QR: pageQr(); break;
    case P_CLOCK: pageClock(); break;
    case P_SUN: pageSun(); break;
    case P_WASTE: pageWaste(); break;
    case P_DAX: pageQuote(quotes[0]); break;
    case P_NDQ: pageQuote(quotes[1]); break;
  }
}

void message(const char *l1, const char *l2 = "", const char *l3 = "", const char *l4 = "") {
  oled.clearBuffer();
  oled.setFont(u8g2_font_helvB08_tf); oled.drawUTF8(0, 10, l1);
  oled.setFont(u8g2_font_helvR08_tf);
  oled.drawUTF8(0, 28, l2); oled.drawUTF8(0, 43, l3); oled.drawUTF8(0, 58, l4);
  oled.sendBuffer();
}

// Slide transition: both pages are rendered once, then frames are composed by shifting buffer columns.
uint8_t frameA[1024], frameB[1024];
void slideTo(int page) {
  uint8_t *buf = oled.getBufferPtr();
  memcpy(frameA, buf, 1024);
  oled.clearBuffer();
  drawPage(page);
  memcpy(frameB, buf, 1024);
  const int FRAMES = 12;
  for (int f = 1; f <= FRAMES; f++) {
    float t = (float)f / FRAMES, e = 1 - (1 - t) * (1 - t) * (1 - t);  // ease-out cubic
    int o = (int)lroundf(e * 128);
    for (int p = 0; p < 8; p++) {
      memcpy(buf + p * 128, frameA + p * 128 + o, 128 - o);
      memcpy(buf + p * 128 + 128 - o, frameB + p * 128, o);
    }
    oled.sendBuffer();
    yield();
  }
}

// ---------------- night mode ----------------
bool isNight() {
  if (!cfg.night || !clockValid() || cfg.nightFrom == cfg.nightTo) return false;
  time_t t = time(nullptr);
  int h = localtime(&t)->tm_hour;
  return cfg.nightFrom > cfg.nightTo ? (h >= cfg.nightFrom || h < cfg.nightTo) : (h >= cfg.nightFrom && h < cfg.nightTo);
}

// The SSD1306 contrast register alone dims only a little; for low levels the pre-charge period and
// VCOMH deselect level are lowered too, which makes the panel much darker.
void applyBrightness(bool force) {
  static int last = -1;
  bool night = isNight();
  int want = night ? (cfg.nightOff ? -2 : cfg.nightBr) : cfg.contrast;
  if (!force && want == last) return;
  last = want;
  if (want == -2) { oled.setPowerSave(1); return; }
  oled.setPowerSave(0);
  bool deep = want < 32;
  oled.sendF("ca", 0xD9, deep ? 0x11 : 0xF1);  // pre-charge period (u8g2 default 0xF1)
  oled.sendF("ca", 0xDB, deep ? 0x00 : 0x40);  // VCOMH deselect level (u8g2 default 0x40)
  oled.setContrast(deep ? want * 8 : want);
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
    struct tm l = *localtime(&now);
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
        value += (d == 0 ? String("Heute") : String(WDAY[localtime(&wx.dayT[d])->tm_wday])) + " " + deg(wx.dayHi[d]) + " / " + deg(wx.dayLo[d]);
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
  JsonObject s = d["sys"].to<JsonObject>();
  s["ver"] = FW_VERSION; s["ota"] = strlen(OTA_PASSWORD) > 0; s["night"] = isNight();
  s["ip"] = WiFi.localIP().toString(); s["gw"] = WiFi.gatewayIP().toString(); s["rssi"] = WiFi.RSSI();
  s["heap"] = ESP.getFreeHeap(); s["up"] = millis() / 1000; s["ssid"] = WiFi.SSID();
  String out;
  serializeJson(d, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

void handleConfig() {
  float oldLat = cfg.lat, oldLon = cfg.lon;
  String oldRouter = cfg.router;
  for (int i = 0; i < P_COUNT; i++) {
    String k = String("p_") + PAGE_KEY[i];
    if (server.hasArg(k)) cfg.pages[i] = server.arg(k) == "1";
    String t = String("t_") + PAGE_KEY[i];
    if (server.hasArg(t)) cfg.secs[i] = constrain(server.arg(t).toInt(), 2, 60);
  }
  if (server.hasArg("order")) setOrder(server.arg("order"));
  if (server.hasArg("sec"))  // all pages at once
    for (int i = 0; i < P_COUNT; i++) cfg.secs[i] = constrain(server.arg("sec").toInt(), 2, 60);
  if (server.hasArg("br")) cfg.contrast = constrain(server.arg("br").toInt(), 0, 255);
  if (server.hasArg("nt")) cfg.night = server.arg("nt") == "1";
  if (server.hasArg("nf")) cfg.nightFrom = constrain(server.arg("nf").toInt(), 0, 23);
  if (server.hasArg("ne")) cfg.nightTo = constrain(server.arg("ne").toInt(), 0, 23);
  if (server.hasArg("nb")) cfg.nightBr = constrain(server.arg("nb").toInt(), 0, 255);
  if (server.hasArg("noff")) cfg.nightOff = server.arg("noff") == "1";
  if (server.hasArg("dt")) { cfg.depTitle = server.arg("dt"); cfg.depTitle.trim(); cfg.depTitle = cfg.depTitle.substring(0, 8); }
  bool wasteChanged = false;
  if (server.hasArg("ws")) {
    cfg.wStreet = server.arg("ws").substring(0, 10);
    cfg.wNo = server.arg("wn").substring(0, 10);
    cfg.wAdd = server.arg("wa").substring(0, 10);
    cfg.wLabel = server.arg("wl").substring(0, 60);
    wasteChanged = true;
  }
  bool stopsChanged = false;
  if (server.hasArg("stops")) {
    JsonDocument s;
    if (!deserializeJson(s, server.arg("stops")) && s.is<JsonArray>()) {
      stopsFromJson(s.as<JsonArrayConst>());
      stopsChanged = true;
    }
  }
  if (server.hasArg("place")) { String p = server.arg("place"); p.trim(); if (p.length()) cfg.place = p.substring(0, 20); }
  if (server.hasArg("lat") || server.hasArg("lon")) {
    String la = server.hasArg("lat") ? server.arg("lat") : String(cfg.lat, 4), lo = server.hasArg("lon") ? server.arg("lon") : String(cfg.lon, 4);
    la.replace(',', '.'); lo.replace(',', '.');
    float lat = la.toFloat(), lon = lo.toFloat();
    if (lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180 && (lat != 0 || lon != 0)) { cfg.lat = lat; cfg.lon = lon; }
  }
  if (server.hasArg("router")) { cfg.router = server.arg("router"); cfg.router.trim(); }
  saveConfig();
  if (cfg.lat != oldLat || cfg.lon != oldLon) { wx.has = false; nextWx = millis(); }
  if (cfg.router != oldRouter) { dsl.has = false; nextDsl = millis(); net.since = 0; nextNet = millis(); }
  if (wasteChanged) { waste.has = false; waste.err = ""; nextWaste = millis(); }
  if (stopsChanged)
    for (int k = 0; k < MAX_STOPS; k++) { deps[k] = Departures(); nextDep[k] = millis(); }
  applyBrightness(true);
  sendState();
}

void handleScreen() {  // raw 128x64 frame buffer for the live preview
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(1024);
  server.send(200, "application/octet-stream", "");
  server.sendContent((const char *)oled.getBufferPtr(), 1024);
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
  oled.clearBuffer();
  oled.setFont(u8g2_font_helvB10_tf);
  oled.drawUTF8(0, 14, title);
  oled.setFont(u8g2_font_helvR08_tf);
  oled.drawUTF8(0, 34, line.c_str());
  if (pct >= 0) {
    oled.drawRFrame(0, 46, 128, 10, 3);
    if (pct > 0) oled.drawRBox(2, 48, max(4, pct * 124 / 100), 6, 2);
  }
  oled.sendBuffer();
}

void setupOta() {
  ArduinoOTA.setHostname(HOSTNAME);
  if (strlen(OTA_PASSWORD)) ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([] {
    oled.setPowerSave(0);
    oled.setContrast(cfg.contrast);
    otaScreen("Update", "Neue Firmware wird geladen", 0);
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    static int lastPct = -1;
    int p = total ? done * 100 / total : 0;
    if (p != lastPct) { lastPct = p; otaScreen("Update", String(p) + " %", p); }
  });
  ArduinoOTA.onEnd([] { otaScreen("Update fertig", "JADE startet neu …", 100); });
  ArduinoOTA.onError([](ota_error_t e) {
    const char *why = e == OTA_AUTH_ERROR ? "Falsches Passwort" : e == OTA_BEGIN_ERROR ? "Kein Platz" :
                      e == OTA_CONNECT_ERROR ? "Verbindung" : e == OTA_RECEIVE_ERROR ? "Empfang" : "Abschluss";
    otaScreen("Update fehlgeschlagen", why, -1);
    delay(3000);
    applyBrightness(true);
  });
  ArduinoOTA.begin();
}

// ---------------- main ----------------
void setup() {
  Serial.begin(115200);
  oled.setBusClock(400000);
  oled.begin();
  LittleFS.begin();
  loadConfig();
  applyBrightness(true);
  message("JADE", "Verbinde mit WLAN …");

  WiFi.hostname(HOSTNAME);
  WiFiManager wm;  // local: frees its memory once connected
  wm.setHostname(HOSTNAME);
  wm.setConnectTimeout(20);
  wm.setAPCallback([](WiFiManager *) {
    Serial.println("Setup-Hotspot aktiv: JADE-Setup");
    message("WLAN einrichten", "iPhone mit dem WLAN", "„JADE-Setup“ verbinden,", "dann 192.168.4.1 öffnen");
  });
  if (!wm.autoConnect("JADE-Setup")) ESP.restart();

  configTime(TZ_BERLIN, "de.pool.ntp.org", "pool.ntp.org");
  setupOta();  // also starts mDNS as jade.local
  MDNS.addService("http", "tcp", 80);
  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", INDEX_HTML); });
  server.on("/api/state", HTTP_GET, sendState);
  server.on("/api/config", HTTP_POST, handleConfig);
  server.on("/screen", HTTP_GET, handleScreen);
  server.on("/wifi", HTTP_POST, handleWifiReset);
  server.begin();

  String ip = WiFi.localIP().toString();
  Serial.println("WLAN verbunden, IP " + ip + ", http://jade.local");
  message("WLAN verbunden", "Einstellungen im Browser:", "jade.local", ip.c_str());
  makeQr();
  delay(3000);
}

bool due(unsigned long t) { return (long)(millis() - t) >= 0; }
bool needWeather() { return cfg.pages[P_NOW] || cfg.pages[P_DAYS] || cfg.pages[P_RAIN]; }

// at most one network request per pass, so the display and web page stay responsive
void fetchOne() {
  if (WiFi.status() != WL_CONNECTED) return;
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
    if (cfg.pages[P_DAX + i] && due(nextQuote[i])) { nextQuote[i] = millis() + (fetchQuote(quotes[i]) ? QUOTE_EVERY : RETRY); return; }
}

bool pageOn(int p) {
  if (!cfg.pages[p]) return false;
  if (p == P_DEP) return cfg.nStops > 0;
  if (p == P_WASTE) return cfg.wStreet.length() > 0;
  if (p >= P_NEWS1 && p <= P_NEWS3) return !news.has || p - P_NEWS1 < news.n;  // skip pages without a headline
  return true;
}

// next page in display order; cur < 0 starts at the top
int nextPage(int cur) {
  int pos = -1;
  for (int o = 0; o < P_COUNT; o++) if (cfg.order[o] == cur) pos = o;
  for (int k = 1; k <= P_COUNT; k++) {
    int p = cfg.order[(pos + k + P_COUNT) % P_COUNT];
    if (pageOn(p)) return p;
  }
  return P_CLOCK;  // nothing enabled: show the clock
}

void loop() {
  ArduinoOTA.handle();
  server.handleClient();
  MDNS.update();

  static int cur = -1;
  static unsigned long shownAt = 0, lastDraw = 0;

  if (cur < 0 || millis() - shownAt >= cfg.secs[cur] * 1000UL || !pageOn(cur)) {
    int nx = nextPage(cur);
    if (cur < 0 || nx == cur) { oled.clearBuffer(); drawPage(nx); oled.sendBuffer(); }
    else slideTo(nx);
    cur = nx;
    shownAt = lastDraw = millis();
    return;
  }

  if (millis() - shownAt > 300) fetchOne();  // network only while the page is still

  if (millis() - lastDraw >= 1000) {  // clock, countdowns, night mode
    applyBrightness(false);
    oled.clearBuffer();
    drawPage(cur);
    oled.sendBuffer();
    lastDraw = millis();
  }
}
