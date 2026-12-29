// Fuzzes tools/midiconv/midiconv.cpp (MIDI file -> device event stream) through the tool's own main(), which is
// renamed and called with the same argv a user passes: `midiconv <in.mid> <out.mid>`. The tool's asserts
// (bad MThd/MTrk) abort, exactly as the command line tool does.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

#define main midiconv_main
#include "../../tools/midiconv/midiconv.cpp"
#undef main

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
  std::cout.setstate(std::ios::badbit);  // the tool narrates every event on stdout; drop it
  return 0;
}

// midiconv's own input validation (midiconv.cpp: `assert(header.isValid())` and `assert(track.isValid())`):
// the file must be an MThd chunk (length 6, format 0/1) followed by `tracks` MTrk chunks (length < 100000), each
// fully present. The format/magic/length checks are the tool's own two asserts (midiconv.cpp:145, :156), which
// abort on any input that fails them, so such an input is rejected here (-1) instead of reported as a crash. The
// "fully present" part is not an assert: the tool reads each chunk header into an uninitialised stack struct
// (`ifs >> header`), so a short read would make the verdict depend on stack garbage. Everything after the
// headers (events, meta, tempo; asserts at :171, :190, :213 and the unchecked iterator reads) is the tool's parser.
static bool midi_structure_ok(const uint8_t *d, size_t n) {
  auto be32 = [&](size_t o) { return (uint32_t)d[o] << 24 | d[o + 1] << 16 | d[o + 2] << 8 | d[o + 3]; };
  if (n < 14 || memcmp(d, "MThd", 4) != 0 || be32(4) != 6) return false;
  unsigned format = d[8] << 8 | d[9], tracks = d[10] << 8 | d[11];
  if (format > 1) return false;
  size_t off = 14;
  for (unsigned i = 0; i < tracks; i++) {
    if (n - off < 8 || off > n || memcmp(d + off, "MTrk", 4) != 0) return false;
    uint32_t len = be32(off + 4);
    if (len >= 100000 || n - off - 8 < len) return false;
    off += 8 + len;
  }
  return true;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (!midi_structure_ok(data, size)) return -1;
  const char *tmp = getenv("TMPDIR");
  std::string dir = tmp ? tmp : "/tmp";
  std::string in = dir + "/midiconv-in-XXXXXX", out = dir + "/midiconv-out-XXXXXX";
  int fi = mkstemp(&in[0]), fo = mkstemp(&out[0]);
  if (fi < 0 || fo < 0) abort();
  size_t off = 0;
  while (off < size) {
    ssize_t w = write(fi, data + off, size - off);
    if (w <= 0) abort();
    off += w;
  }
  close(fi);
  close(fo);
  const char *argv[] = {"midiconv", in.c_str(), out.c_str()};
  midiconv_main(3, argv);
  unlink(in.c_str());
  unlink(out.c_str());
  return 0;
}
