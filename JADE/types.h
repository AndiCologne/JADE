#pragma once
#include <Arduino.h>
// Kept in a header so the Arduino prototype generator sees them before the functions that use them.
struct Quote {
  const char *title, *symbol;
  bool has; unsigned long okMs; String err;
  double price, prev; uint8_t n; float pts[40];
};

// One departure board row: a stop platform (fixes the direction) and a line
struct Stop { String id, line, name, to; };
struct Departures { bool has = false; unsigned long okMs = 0; String err; uint8_t n = 0; time_t t[4]; };
