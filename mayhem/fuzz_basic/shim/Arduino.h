// Host stand-in for the firmware's source/arduino/Arduino.h (same content minus the BIOS).
#pragma once
#include "../../../system/apps_featured/118_basic/source/terminal-basic/basic.h"
#include "../../../system/apps_featured/118_basic/source/terminal-basic/basic_config.hpp"
#include "../../../system/apps_featured/118_basic/source/terminal-basic/avr/pgmspace.h"
namespace BASIC {
const pointer_t PROGRAMSIZE = 1024 * 4;
const pointer_t SINGLE_PROGSIZE = PROGRAMSIZE;
}
// Arduino's min()/max() (the firmware gets them from library.h)
template <class A, class B> inline auto min(A a, B b) -> decltype(a < b ? a : b) { return a < b ? a : b; }
template <class A, class B> inline auto max(A a, B b) -> decltype(a > b ? a : b) { return a > b ? a : b; }
