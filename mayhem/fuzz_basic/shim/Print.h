// Host stand-in for the Arduino Print class (the firmware's arduino/Print.h pulls in the BIOS).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <assert.h>
class Print {
 public:
  virtual ~Print() {}
  size_t print(char c) { write(c); return 0; }
  size_t print(int i) { char buf[32]; snprintf(buf, sizeof buf, "%d", i); print(buf); return 0; }
  size_t print(long i) { char buf[32]; snprintf(buf, sizeof buf, "%d", (int)i); print(buf); return 0; }
  size_t print(int, int) { return 0; }
  size_t print(char *msg) { while (*msg) write(*msg++); return 0; }
  size_t print(const char *msg) { while (*msg) write(*msg++); return 0; }
  size_t println() { write('\n'); return 0; }
  virtual size_t write(uint8_t) { return 0; }
};
