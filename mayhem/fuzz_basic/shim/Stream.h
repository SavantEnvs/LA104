// Host stand-in for the Arduino Stream class: an input stream that is always empty (INPUT statements get EOF).
#pragma once
#include "Printable.h"
class Stream {
 public:
  virtual ~Stream() {}
  virtual int available() { return 0; }
  virtual size_t write(uint8_t) { return 0; }
  virtual void flush() {}
  virtual int peek() { return -1; }
  virtual int read() { return -1; }
  void println() {}
  void print() {}
  void print(int, int) {}
  void print(char *) {}
  void print(const char *) {}
  void print(const Printable &) {}
  void setTimeout(int) {}
  size_t readBytes(int) { return 0; }
  size_t readBytes(uint8_t *, int) { return 0; }
};
