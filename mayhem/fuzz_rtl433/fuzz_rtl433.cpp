// Fuzzes the rtl_433 pulse demodulators and the device decoders of tools/rtl433/rtltest: a pulse/gap-width
// sequence in, decoded JSON out. The project's main.cpp is included whole (built with -Dmain=rtl433_demo_main)
// so the harness runs the same per-decoder loop as its convert(): update_protocol, run_ook_demod, with the
// project's own output handler. Input: little-endian uint16 widths in microseconds, [pulse, gap, pulse, gap, ...].
//
// bt_rain is the one decoder left out of the loop. bt_rain_callback (devices/bt_rain.c:39) indexes
// bits_per_row[-1] whenever bitbuffer_find_repeated_row() finds no repeated row, which UBSan halts on for almost
// every input and hides the other decoders; it is kept as a known finding (mayhem/known-findings/fuzz_rtl433).
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define main rtl433_demo_main
#include "../../tools/rtl433/rtltest/main.cpp"
#undef main

// alloc.c is the WebAssembly bump allocator; on the host libc replaces it, so its reset hook is a no-op.
extern "C" void allocreset() {}

static void run_all_but_bt_rain(int *sequence, int length) {
  allocreset();
  pulse_data_t pulse_data;
  pulse_data.sample_rate = 1000000;
  pulse_data.num_pulses = 0;
  for (int i = 0; i < length / 2; i++) {
    pulse_data.pulse[pulse_data.num_pulses] = sequence[i * 2];
    pulse_data.gap[pulse_data.num_pulses++] = sequence[i * 2 + 1];
  }
  pulse_data.gap[pulse_data.num_pulses - 1] = 10000;

  output = data_output_buffer_create();
  *output->file++ = '[';
  *output->file = 0;

  int nid = 0;
#define DECL(name)                                   \
  name.protocol_num = nid++;                         \
  if (&name != &bt_rain) {                           \
    update_protocol(&name);                          \
    name.output_fn = data_acquired_handler;          \
    run_ook_demod(&name, &pulse_data);               \
  }
  DEVICES
#undef DECL
  *output->file++ = ']';
  *output->file = 0;
  data_output_free(output);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // convert() needs at least one pulse/gap pair (it writes gap[num_pulses - 1]); the pulse_data arrays hold
  // 1024 entries of the JS caller's int buffer.
  size_t n = size / 2;
  n &= ~(size_t)1;
  if (n < 2 || n > 1024) return -1;
  int seq[1024];
  for (size_t i = 0; i < n; i++) seq[i] = data[2 * i] | (data[2 * i + 1] << 8);
  run_all_but_bt_rain(seq, (int)n);
  return 0;
}
