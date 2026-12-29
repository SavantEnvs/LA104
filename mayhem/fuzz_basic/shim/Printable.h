#pragma once
#include "Print.h"
class Printable { public: virtual size_t printTo(Print &) const { return 0; } };
