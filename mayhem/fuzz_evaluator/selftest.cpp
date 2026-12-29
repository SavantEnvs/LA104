// Functional test of CEvaluator::Evaluate: known RPC text in -> known return value out.
#include "host.h"
#include <stdarg.h>

extern "C" {
int t_add(int a, int b) { return a + b; }
int t_sum3(int a, int b, int c) { return a * 100 + b * 10 + c; }
int t_neg(int a) { return -a; }
int t_len(char *s) { return (int)strlen(s); }
int t_ifl(float f) { return (int)(f * 10.0f); }
int t_area(CRect &r) { return (r.right - r.left) * (r.bottom - r.top); }
int t_is(int a, char *s) { return a + (int)strlen(s); }
int t_none() { return 77; }
}
HOST_THUNK(th_add, t_add);
HOST_THUNK(th_sum3, t_sum3);
HOST_THUNK(th_neg, t_neg);
HOST_THUNK(th_len, t_len);
HOST_THUNK(th_ifl, t_ifl);
HOST_THUNK(th_area, t_area);
HOST_THUNK(th_is, t_is);
HOST_THUNK(th_none, t_none);
extern "C" { void th_add(); void th_sum3(); void th_neg(); void th_len(); void th_ifl(); void th_area(); void th_is(); void th_none(); }

extern "C" void host_assert(const char *f, int l, const char *c) { fprintf(stderr, "assert %s:%d %s\n", f, l, c); abort(); }
namespace BIOS { namespace DBG { int Print(const char *fmt, ...) { va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a); fputc('\n', stderr); return 0; } } }
namespace RPC {
uint32_t GetProcAddress(char *n) {
  struct { const char *n; void (*f)(); } t[] = {{"ADD", th_add}, {"SUM3", th_sum3}, {"NEG", th_neg}, {"LEN", th_len},
      {"IFL", th_ifl}, {"AREA", th_area}, {"IS", th_is}, {"NONE", th_none}};
  for (auto &e : t) if (!strcmp(n, e.n)) return (uint32_t)(uintptr_t)e.f;
  return 0;
}
}
#include "evaluator.h"

int main() {
  const char *cmds[] = {"ADD(2, 3)", "ADD(0x10,0x20)", "SUM3(1,2,3)", "NEG(5)", "LEN(\"hello\")", "IFL(2.5)",
      "AREA(CRect(1,2,11,22))", "IS(4,\"abc\")", "NONE()", "NOPAREN", "MISSING(1)"};
  for (const char *c : cmds) {
    char buf[128];
    strncpy(buf, c, sizeof buf);
    CEvaluator ev;
    printf("%s => %u\n", c, ev.Evaluate(buf));
  }
  return 0;
}
