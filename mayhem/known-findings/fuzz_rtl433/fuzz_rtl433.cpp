// Fuzzes the rtl_433 pulse demodulators + all ~100 device decoders of tools/rtl433/rtltest through the
// project's own entry point, convert() (main.cpp): a pulse/gap-width sequence in, decoded JSON out. The input is
// little-endian uint16 widths in microseconds, [pulse, gap, pulse, gap, ...].
#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern "C" char *convert(int *sequence, int length);
extern "C" int *buffer();
// tools/rtl433/rtltest/alloc.c is the WebAssembly bump allocator (it redefines malloc/free); on the host it
// is replaced by libc, so its reset hook is a no-op.
extern "C" void allocreset() {}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // The JS caller fills the 1024-int buffer() and passes the count; convert() needs at least one
  // pulse/gap pair (it writes gap[num_pulses - 1]).
  size_t n = size / 2;
  n &= ~(size_t)1;
  if (n < 2 || n > 1024) return -1;
  int *seq = buffer();
  for (size_t i = 0; i < n; i++) seq[i] = data[2 * i] | (data[2 * i + 1] << 8);
  convert(seq, (int)n);
  return 0;
}
