// Fuzzes the LA104 BASIC app's interpreter (system/apps_featured/118_basic, terminal-basic): the fuzz bytes are
// typed into the REPL line by line (BASIC::Interpreter::exec(), exactly as the app's CBasic::Init feeds its
// startup script), then a RUN/direct statement is stepped with Interpreter::step() under a fixed step budget so
// a GOTO loop ends. The Arduino/BIOS layer is a host shim in mayhem/fuzz_basic/shim; the interpreter is unchanged.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <Arduino.h>
#include "basic_interpreter.hpp"

// HAL hooks the app defines in main.cpp (random, time) and the terminal HAL.
uint32_t HAL_random_generate(uint32_t max) { return max ? rand() % max : 0; }
void HAL_random_seed(uint32_t seed) { srand(seed); }
uint32_t HAL_time_gettime_ms() { static uint32_t t; return t += 10; }  // monotonic, deterministic
void HAL_time_sleep_ms(uint32_t) {}
void HAL_update() {}

// Output sink: the firmware's Output class draws glyphs on the LCD; here every character is dropped.
class Output : public VT100::Print {
 public:
  void clear() override {}
 protected:
  uint8_t getCursorX() override { return 0; }
  void setCursor(uint8_t, uint8_t) override {}
  void setCursorX(uint8_t) override {}
  void writeChar(uint8_t) override {}
  void addAttribute(VT100::TextAttr) override {}
  void resetAttributes() override {}
 public:
  size_t write(uint8_t c) override { return VT100::Print::write(c); }
};

static const int kStepBudget = 20000;  // interpreter steps per input, so an infinite BASIC loop terminates

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // CTokenizer in main.cpp asserts a line fits the interpreter's input buffer (PROGSTRINGSIZE); the firmware
  // never hands the interpreter a longer one, so such inputs are rejected here.
  size_t run = 0;
  for (size_t i = 0; i < size; i++) {
    run = data[i] == '\n' ? 0 : run + 1;
    if (run >= PROGSTRINGSIZE - 1) return -1;
  }
  Stream in;
  Output out;
  BASIC::Interpreter basic(in, out, BASIC::SINGLE_PROGSIZE);
  basic.newProgram();
  int budget = kStepBudget;
  size_t pos = 0;
  while (pos < size) {
    size_t end = pos;
    while (end < size && data[end] != '\n') end++;
    memset(basic._inputBuffer, 0, PROGSTRINGSIZE);
    memcpy(basic._inputBuffer, data + pos, end - pos);
    basic._inputPosition = 0;
    basic.exec();
    while (basic._state == BASIC::Interpreter::EXECUTE && budget-- > 0) basic.step();
    if (budget <= 0) break;
    pos = end + 1;
  }
  return 0;
}
