#pragma once
#include <Arduino.h>
// Kept in a header so the Arduino prototype generator sees them before the functions that use them.
struct Quote {
  const char *title, *symbol, *spoken;
  bool has; unsigned long okMs; String err;
  double price, prev; uint8_t n; float pts[40];
};

// One departure board row: a stop platform (fixes the direction) and a line
struct Stop { String id, line, name, to; };
struct Departures { bool has = false; unsigned long okMs = 0; String err; uint8_t n = 0; time_t t[4]; };

struct DslData { bool has = false; float down = 0, up = 0; unsigned long okMs = 0; String err; };
struct WxData {
  bool has = false; unsigned long okMs = 0; String err;
  float temp = 0; int code = 0; bool isDay = true;
  time_t dayT[3] = {0, 0, 0}; int dayCode[3] = {0, 0, 0}; float dayHi[3] = {0, 0, 0}, dayLo[3] = {0, 0, 0}; int dayPop[3] = {0, 0, 0};
  time_t rainT0 = 0; uint8_t rainN = 0; uint8_t rain[96];  // precipitation per 15 min in 0.1 mm
};
struct WasteData { bool has = false; unsigned long okMs = 0; String err; long day[3][2] = {}; };
struct NetData {
  bool has = false; unsigned long okMs = 0; String err;
  int ms = -1; uint8_t n = 0; uint16_t hist[40];  // latency history, oldest first
  bool online = true; time_t since = 0;           // since: start of the current connection (or of the outage)
  time_t lastOut = 0; long lastOutSecs = -1;      // last outage seen by JADE itself, with duration (-1 unknown)
};
struct NewsData { bool has = false; unsigned long okMs = 0; String err; String title[3], time[3], text[3]; uint8_t n = 0; };
struct BreakData {  // tagesschau Eilmeldung
  bool has = false; unsigned long okMs = 0; String err;
  bool active = false, test = false; unsigned long since = 0;
  String id, title, text, time;
};

// touch gesture state
struct Touch { bool down = false; int x0 = 0, y0 = 0, x = 0, y = 0; unsigned long t0 = 0; };
