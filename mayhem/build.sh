#!/usr/bin/env bash
# Builds the LA104 host harness for the webusbosc RPC evaluator (fuzz + standalone) and its selftest.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE COVERAGE_FLAGS
: "${SRC:=/mayhem}"
cd "$SRC"

V3=system/apps_featured/69_webusbosc/source/v3
H=mayhem/fuzz_evaluator
# -no-pie: the firmware stores function addresses in uint32_t, so host code addresses must fit in 32 bits.
# -fno-sanitize=function: the evaluator deliberately calls stubs through casted function pointers
# (that is what the firmware does with real BIOS functions); every other UBSan check stays halting.
# -fpermissive-style pointer<->uint32 casts are warnings in clang; silenced here.
CXXF="-O1 -std=c++17 -fno-pie -no-pie -Wno-everything -I$H -I$V3"

# Sanitized fuzz harness + standalone reproducer. The libFuzzer binary needs SanCov on the fuzzed code
# (-fsanitize=fuzzer-no-link); the standalone reproducer is built from separate, non-SanCov objects.
FZ="-fsanitize=fuzzer-no-link"
$CXX $SANITIZER_FLAGS $FZ -fno-sanitize=function $DEBUG_FLAGS $CXXF -c "$H/fuzz_evaluator.cpp" -o /tmp/fuzz_evaluator.o
$CXX $SANITIZER_FLAGS -fno-sanitize=function $DEBUG_FLAGS $CXXF -c "$H/fuzz_evaluator.cpp" -o /tmp/fuzz_evaluator_sa.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o /tmp/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o /tmp/standalone_main.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -no-pie $LIB_FUZZING_ENGINE /tmp/fuzz_evaluator.o /tmp/lsan_off.o -o /mayhem/fuzz_evaluator
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -no-pie /tmp/fuzz_evaluator_sa.o /tmp/lsan_off.o /tmp/standalone_main.o -o /mayhem/fuzz_evaluator-standalone

# Selftest with the project's normal flags (no sanitizers).
$CXX -O1 $COVERAGE_FLAGS $CXXF "$H/selftest.cpp" -o /mayhem/evaluator_selftest

# ---- midiconv (tools/midiconv): the tool's own main() in-process ----
MX="-O1 -std=c++17 -w -include algorithm -include cassert -include cstring -include cstdint"
$CXX $SANITIZER_FLAGS $FZ $DEBUG_FLAGS $MX -c mayhem/fuzz_midiconv/fuzz_midiconv.cpp -o /tmp/fuzz_midiconv.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $MX -c mayhem/fuzz_midiconv/fuzz_midiconv.cpp -o /tmp/fuzz_midiconv_sa.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE /tmp/fuzz_midiconv.o /tmp/lsan_off.o -o /mayhem/fuzz_midiconv
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS /tmp/fuzz_midiconv_sa.o /tmp/lsan_off.o /tmp/standalone_main.o -o /mayhem/fuzz_midiconv-standalone

# ---- elfdump (tools/elfdump): the tool's own CWndUserManager_ElfExecute over an in-memory image ----
EX="-O1 -std=c++11 -w -include cstdint -include cstring -include cstdio"
$CXX $SANITIZER_FLAGS $FZ $DEBUG_FLAGS $EX -Itools/elfdump -c mayhem/fuzz_elfdump/fuzz_elfdump.cpp -o /tmp/fuzz_elfdump.o
$CXX $SANITIZER_FLAGS $FZ $DEBUG_FLAGS $EX -Itools/elfdump -c tools/elfdump/Serialize.cpp -o /tmp/elfdump_serialize.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $EX -Itools/elfdump -c mayhem/fuzz_elfdump/fuzz_elfdump.cpp -o /tmp/fuzz_elfdump_sa.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $EX -Itools/elfdump -c tools/elfdump/Serialize.cpp -o /tmp/elfdump_serialize_sa.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE /tmp/fuzz_elfdump.o /tmp/elfdump_serialize.o /tmp/lsan_off.o -o /mayhem/fuzz_elfdump
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS /tmp/fuzz_elfdump_sa.o /tmp/elfdump_serialize_sa.o /tmp/lsan_off.o /tmp/standalone_main.o -o /mayhem/fuzz_elfdump-standalone

# ---- terminal-basic (system/apps_featured/118_basic): the BASIC interpreter behind a host Arduino shim ----
BT=system/apps_featured/118_basic/source/terminal-basic
BS=mayhem/fuzz_basic/shim
# alignment relaxed: the interpreter stores Line records at odd addresses by design (Cortex-M3 and AVR cope), so
# basic_program.cpp:488 would halt on the very first stored program line; function: calls through cast pointers.
# float-cast-overflow relaxed: the interpreter converts BASIC REAL values to int/long with plain C casts (6 of the 13
# defects of run 1, basic_value.c:159/:201, basic_parser_value.cpp:156/:275, basic_internalfuncs.cpp:394 ...), one root
# cause that halted the run before the buffer-size and index code behind it. ASan and the other UBSan checks stay on.
BF="-I$BS -I$BT -fno-sanitize=function,alignment,float-cast-overflow"
bcc() { # bcc <sancov-flags> <object dir>: compile the interpreter + harness into <object dir>
  mkdir -p "$2"
  for f in basic_dataparser basic_functionblock basic_internalfuncs basic_interpreterw basic_lexerw basic_math \
           basic_parser_value basic_parserw basic_program vt100; do
    $CXX $SANITIZER_FLAGS $1 $DEBUG_FLAGS -O1 -std=c++11 -w $BF -c "$BT/$f.cpp" -o "$2/$f.o"
  done
  for f in HAL basic basic_lexer basic_lexer_en basic_parser basic_value tools; do
    $CC $SANITIZER_FLAGS $1 $DEBUG_FLAGS -O1 -w $BF -c "$BT/$f.c" -o "$2/c_$f.o"
  done
  $CXX $SANITIZER_FLAGS $1 $DEBUG_FLAGS -O1 -std=c++11 -w $BF -c mayhem/fuzz_basic/fuzz_basic.cpp -o "$2/fuzz_basic.o"
}
bcc "$FZ" /tmp/tb_fz
bcc "" /tmp/tb_sa
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE /tmp/tb_fz/*.o /tmp/lsan_off.o -lm -o /mayhem/fuzz_basic
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS /tmp/tb_sa/*.o /tmp/lsan_off.o /tmp/standalone_main.o -lm -o /mayhem/fuzz_basic-standalone

# ---- rtl433 (tools/rtl433/rtltest): pulse demodulators + device decoders, bt_rain skipped (see harness) ----
RD=tools/rtl433/rtltest
rcc() { # rcc <sancov-flags> <object dir>
  mkdir -p "$2"
  for f in bitbuffer pulse_demod util data decoder_util $(cd $RD/devices && ls *.c | grep -v '^flex\.c$' | sed 's/\.c$//; s/^/devices\//'); do
    $CC $SANITIZER_FLAGS $1 $DEBUG_FLAGS -O1 -w -I$RD -c "$RD/$f.c" -o "$2/$(basename $f).o"
  done
  $CXX $SANITIZER_FLAGS $1 $DEBUG_FLAGS -O1 -std=c++11 -w -I$RD -c mayhem/fuzz_rtl433/fuzz_rtl433.cpp -o "$2/fuzz_rtl433.o"
}
rcc "$FZ" /tmp/rt_fz
rcc "" /tmp/rt_sa
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE /tmp/rt_fz/*.o /tmp/lsan_off.o -lm -o /mayhem/fuzz_rtl433
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS /tmp/rt_sa/*.o /tmp/lsan_off.o /tmp/standalone_main.o -lm -o /mayhem/fuzz_rtl433-standalone

# ---- upstream's own host tests (system/apps/test41_alchemy/test, system/apps_featured/80_rftool/test) ----
# Both are bit-rotted on a modern g++: missing standard includes, and Bios.h needs SectorSize. These flags fix that
# from outside; the tests themselves are unchanged. They read ../logs relative to their directory (test.sh cd's there).
UX="-std=c++11 -w -DSectorSize=512 -include cstdarg -include cstdio -include cstdlib -include cstring -include cstdint"
$CXX -O1 $COVERAGE_FLAGS $UX system/apps/test41_alchemy/test/main.cpp -o /mayhem/upstream_alchemy_test
$CXX -O1 $COVERAGE_FLAGS $UX system/apps_featured/80_rftool/test/test.cpp -o /mayhem/upstream_rftool_test
