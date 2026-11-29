// JADE – Just another DevicE. Info display for ideaspark NodeMCU ESP8266 with 0.96" OLED (SSD1306, SDA=GPIO12, SCL=GPIO14)
// Pages: DSL line speed (FRITZ!Box UPnP), current weather, 3-day forecast, rain countdown (Open-Meteo),
// DAX and NASDAQ Composite (Yahoo Finance). Web settings at http://jade.local (iOS Settings style).
// WLAN setup via hotspot "JADE-Setup".

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <WiFiManager.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <U8g2lib.h>
#include <time.h>
#include "web.h"
#include "types.h"

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, /*clock=*/14, /*data=*/12);
ESP8266WebServer server(80);
WiFiManager wm;

const char *HOSTNAME = "jade";
const char *TZ_BERLIN = "CET-1CEST,M3.5.0,M10.5.0/3";
const unsigned long DSL_EVERY = 10UL * 60000, WX_EVERY = 10UL * 60000, QUOTE_EVERY = 2UL * 60000, RETRY = 60000;

enum { P_DSL, P_NOW, P_DAYS, P_RAIN, P_DAX, P_NDQ, P_COUNT };
const char *const PAGE_KEY[P_COUNT] = {"dsl", "now", "days", "rain", "dax", "ndq"};
const char *const PAGE_NAME[P_COUNT] = {"DSL-Leitung", "Wetter aktuell", "3-Tage-Vorhersage", "Regen", "DAX", "NASDAQ Composite"};
const char *const WDAY[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};

// ---------------- configuration ----------------
struct Config {
  bool pages[P_COUNT] = {true, true, true, true, true, true};
  uint16_t pageSec = 5;
  uint8_t contrast = 200;
  String place = "Köln";
  float lat = 50.941, lon = 6.958;  // Köln, city centre (change in the web interface)
  String router = "";               // empty = default gateway (FRITZ!Box)
} cfg;

void loadConfig() {
  File f = LittleFS.open("/config.json", "r");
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
  cfg.pageSec = constrain((int)(d["pageSec"] | 5), 2, 60);
  cfg.contrast = d["contrast"] | cfg.contrast;
  cfg.place = d["place"] | cfg.place.c_str();
  cfg.lat = d["lat"] | cfg.lat;
  cfg.lon = d["lon"] | cfg.lon;
  cfg.router = d["router"] | cfg.router.c_str();
}

void saveConfig() {
  JsonDocument d;
  for (int i = 0; i < P_COUNT; i++) d["pages"][PAGE_KEY[i]] = cfg.pages[i];
  d["pageSec"] = cfg.pageSec; d["contrast"] = cfg.contrast;
  d["place"] = cfg.place; d["lat"] = cfg.lat; d["lon"] = cfg.lon; d["router"] = cfg.router;
  File f = LittleFS.open("/config.json", "w");
  if (f) { serializeJson(d, f); f.close(); }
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

unsigned long nextDsl = 0, nextWx = 0, nextQuote[2] = {0, 0};

long xmlLong(const String &s, const char *tag) {
  String open = String("<") + tag + ">";
  int i = s.indexOf(open);
  return i < 0 ? -1 : s.substring(i + open.length()).toInt();
}

bool fetchDsl() {
  WiFiClient c;
  HTTPClient h;
  String host = cfg.router.length() ? cfg.router : WiFi.gatewayIP().toString();
  h.setTimeout(5000);
  if (!h.begin(c, "http://" + host + ":49000/igdupnp/control/WANCommonIFC1")) { dsl.err = "Adresse ungültig"; return false; }
  h.addHeader("Content-Type", "text/xml; charset=\"utf-8\"");
  h.addHeader("SoapAction", "urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1#GetCommonLinkProperties");
  int code = h.POST(F("<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                      "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
                      "<u:GetCommonLinkProperties xmlns:u=\"urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1\"/>"
                      "</s:Body></s:Envelope>"));
  if (code != 200) { dsl.err = "HTTP " + String(code); h.end(); return false; }
  String r = h.getString();
  h.end();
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
  std::unique_ptr<BearSSL::WiFiClientSecure> c(new BearSSL::WiFiClientSecure);
  c->setInsecure();  // public, read-only quote; no certificate store on the ESP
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
  else if (i <= P_RAIN) { has = wx.has; okMs = wx.okMs; err = wx.err; }
  else { const Quote &q = quotes[i - P_DAX]; has = q.has; okMs = q.okMs; err = q.err; }
  error = err.length() > 0;
  status = error ? "Fehler: " + err + (has ? ", letzter Wert " + ago(okMs) : String("")) : has ? ago(okMs) : String("Wird geladen …");
  value = "";
  if (!has) return;
  switch (i) {
    case P_DSL: value = fmtNum(dsl.down, 1, false) + " ↓  " + fmtNum(dsl.up, 1, false) + " ↑ Mbit/s"; break;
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
    default: {
      const Quote &q = quotes[i - P_DAX];
      value = fmtNum(q.price, 2, true) + "  " + pctText(pct(q));
    }
  }
}

void sendState() {
  JsonDocument d;
  JsonArray pages = d["pages"].to<JsonArray>();
  for (int i = 0; i < P_COUNT; i++) {
    String v, s; bool e;
    pageSummary(i, v, s, e);
    JsonObject p = pages.add<JsonObject>();
    p["k"] = PAGE_KEY[i]; p["n"] = PAGE_NAME[i]; p["on"] = cfg.pages[i]; p["v"] = v; p["s"] = s; p["e"] = e;
  }
  JsonObject c = d["cfg"].to<JsonObject>();
  c["sec"] = cfg.pageSec; c["br"] = cfg.contrast; c["place"] = cfg.place;
  c["lat"] = String(cfg.lat, 4); c["lon"] = String(cfg.lon, 4); c["router"] = cfg.router;
  JsonObject s = d["sys"].to<JsonObject>();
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
  }
  if (server.hasArg("sec")) cfg.pageSec = constrain(server.arg("sec").toInt(), 2, 60);
  if (server.hasArg("br")) { cfg.contrast = constrain(server.arg("br").toInt(), 0, 255); oled.setContrast(cfg.contrast); }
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
  if (cfg.router != oldRouter) { dsl.has = false; nextDsl = millis(); }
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
  wm.resetSettings();
  ESP.restart();
}

// ---------------- main ----------------
void setup() {
  Serial.begin(115200);
  oled.setBusClock(400000);
  oled.begin();
  LittleFS.begin();
  loadConfig();
  oled.setContrast(cfg.contrast);
  message("JADE", "Verbinde mit WLAN …");

  WiFi.hostname(HOSTNAME);
  wm.setHostname(HOSTNAME);
  wm.setConnectTimeout(20);
  wm.setAPCallback([](WiFiManager *) {
    Serial.println("Setup-Hotspot aktiv: JADE-Setup");
    message("WLAN einrichten", "iPhone mit dem WLAN", "„JADE-Setup“ verbinden,", "dann 192.168.4.1 öffnen");
  });
  if (!wm.autoConnect("JADE-Setup")) ESP.restart();

  configTime(TZ_BERLIN, "de.pool.ntp.org", "pool.ntp.org");
  MDNS.begin(HOSTNAME);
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
  delay(3000);
}

bool due(unsigned long t) { return (long)(millis() - t) >= 0; }
bool needWeather() { return cfg.pages[P_NOW] || cfg.pages[P_DAYS] || cfg.pages[P_RAIN]; }

// at most one network request per pass, so the display and web page stay responsive
void fetchOne() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (cfg.pages[P_DSL] && due(nextDsl)) { nextDsl = millis() + (fetchDsl() ? DSL_EVERY : RETRY); return; }
  if (needWeather() && due(nextWx)) { nextWx = millis() + (fetchWeather() ? WX_EVERY : RETRY); return; }
  for (int i = 0; i < 2; i++)
    if (cfg.pages[P_DAX + i] && due(nextQuote[i])) { nextQuote[i] = millis() + (fetchQuote(quotes[i]) ? QUOTE_EVERY : RETRY); return; }
}

int nextPage(int cur) {
  for (int k = 1; k <= P_COUNT; k++) {
    int p = (cur + k + P_COUNT) % P_COUNT;
    if (cfg.pages[p]) return p;
  }
  return P_DSL;  // nothing enabled: show DSL
}

void loop() {
  server.handleClient();
  MDNS.update();

  static int cur = -1;
  static unsigned long shownAt = 0, lastDraw = 0;

  if (cur < 0 || millis() - shownAt >= cfg.pageSec * 1000UL || !cfg.pages[cur]) {
    int nx = nextPage(cur < 0 ? P_COUNT - 1 : cur);
    if (cur < 0 || nx == cur) { oled.clearBuffer(); drawPage(nx); oled.sendBuffer(); }
    else slideTo(nx);
    cur = nx;
    shownAt = lastDraw = millis();
    return;
  }

  if (millis() - shownAt > 300) fetchOne();  // network only while the page is still

  if (millis() - lastDraw >= 1000) {  // clock and rain countdown
    oled.clearBuffer();
    drawPage(cur);
    oled.sendBuffer();
    lastDraw = millis();
  }
}
