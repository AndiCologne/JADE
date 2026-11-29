#pragma once
#include <Arduino.h>
// Kept in a header so the Arduino prototype generator sees it before the functions that use it.
struct Quote {
  const char *title, *symbol;
  bool has; unsigned long okMs; String err;
  double price, prev; uint8_t n; float pts[40];
};
