// Host shim for the LA104 webusbosc RPC evaluator (system/apps_featured/69_webusbosc/source/v3/evaluator.h).
// The firmware calls the function it finds through a 32-bit Thumb pointer (`ptr|1`). On the x86-64 host
// we keep that exact call: the stubs below are 16-byte aligned and start with a 1-byte `nop`, so
// entering at `addr|1` skips it, and the binary is linked non-PIE so addresses fit in uint32_t.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct CRect {
  int left, top, right, bottom;
  CRect() : left(0), top(0), right(0), bottom(0) {}
  CRect(int l, int t, int r, int b) : left(l), top(t), right(r), bottom(b) {}
};

// The firmware's _HandleAssertion prints and then hangs forever (`while (1);`, main.cpp).
// A hang on a malformed message is a finding, so the host version aborts instead.
extern "C" void host_assert(const char *file, int line, const char *cond);
#define _ASSERT(e) { if (!(e)) host_assert(__FILE__, __LINE__, #e); }

#define HOST_THUNK(sym, target) \
  asm(".text\n.balign 16\n.globl " #sym "\n" #sym ":\n nop\n jmp " #target "\n")
