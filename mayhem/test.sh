#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

passed=0; failed=0

# 1. upstream's host tests (built by build.sh), each diffed against its golden output. They read ../logs, so they
# run from their own test directory.
run_golden() { # run_golden <name> <test dir> <binary> <golden>
  local got
  [ -x "$3" ] || { echo "missing $3 (build.sh bug)" >&2; failed=$((failed+1)); return; }
  got=$(cd "$2" && "$3" 2>/dev/null | od -c)
  if [ "$got" = "$(od -c < "$4")" ]; then passed=$((passed+1)); else failed=$((failed+1)); echo "FAIL: $1 output differs from $4" >&2; fi
}
run_golden alchemy "$SRC/system/apps/test41_alchemy/test" "$SRC/upstream_alchemy_test" "$SRC/mayhem/golden/alchemy.txt"
run_golden rftool "$SRC/system/apps_featured/80_rftool/test" "$SRC/upstream_rftool_test" "$SRC/mayhem/golden/rftool.txt"

# 2. the evaluator selftest, line by line against expected.txt.
out=$("$SRC/evaluator_selftest" 2>/dev/null) || { echo "selftest failed/missing" >&2; emit_ctrf "la104-tests" "$passed" $((failed+1)) 0; exit 1; }
n=$(wc -l < "$SRC/mayhem/fuzz_evaluator/expected.txt")
for i in $(seq 1 "$n"); do
  want=$(sed -n "${i}p" "$SRC/mayhem/fuzz_evaluator/expected.txt")
  got=$(printf '%s\n' "$out" | sed -n "${i}p")
  if [ "$got" = "$want" ]; then passed=$((passed+1)); else failed=$((failed+1)); echo "FAIL: want '$want' got '$got'" >&2; fi
done
emit_ctrf "la104-tests" "$passed" "$failed" 0
