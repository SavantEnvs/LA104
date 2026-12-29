// Fuzzes CEvaluator::Evaluate, the USB-CDC RPC text parser of the LA104 webusbosc app
// (the code fixed upstream by commit 5ecea19f3b). BIOS/MEMORY targets are no-op stubs, so
// parsing is real but nothing touches hardware.
#include "host.h"

#define NAKED __attribute__((naked, aligned(16), used, noinline))
#define STUB_BODY asm volatile(".byte 0x90\n xor %eax,%eax\n ret\n")

// Every RPC target is a no-op stub. The 1-byte nop makes `addr|1` (the Thumb-bit call in Evaluate) land on
// the real entry.
extern "C" NAKED int rpc_stub() { STUB_BODY; }

namespace BIOS { namespace DBG { NAKED int Print(const char *, ...) { STUB_BODY; } } }

extern "C" void host_assert(const char *, int, const char *) { abort(); }

// Same names as rpc.h (LA104 build), whose function-pointer table doesn't compile with 64-bit pointers.
namespace RPC {
uint32_t GetProcAddress(char *name) {
  static const char *const names[] = {"DBG::Print", "MEM::GetBufferPtr", "MEM::GetBufferSize", "MEM::Write", "MEM::Read",
      "MEM::Read32", "MEM::Write32", "MEM::Mask32", "IO::PinMode", "IO::DigitalWrite", "IO::DigitalRead",
      "LCD::BufferBegin", "LCD::BufferWrite", "LCD::Background", "LCD::Bar", "LCD::DrawSymbol", "LCD::Print"};
  for (const char *n : names)
    if (strcmp(name, n) == 0) return (uint32_t)(uintptr_t)&rpc_stub;
  return 0;
}
}
#include "evaluator.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // main.cpp's receive callback copies the packet into `command` and NUL-terminates it.
  char buf[512];
  if (size >= sizeof(buf)) return -1;  // firmware command buffer limit (USB packet <= 64 bytes in practice)
  memcpy(buf, data, size);
  buf[size] = 0;
  CEvaluator ev;
  ev.Evaluate(buf);
  return 0;
}
