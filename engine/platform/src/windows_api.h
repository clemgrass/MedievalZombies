#pragma once

// windows.h, recortado. Es el único header que lo incluye, y solo lo usan los _windows.cpp.
//
//   WIN32_LEAN_AND_MEAN   sin sockets, DDE ni lo demás que casi nadie usa
//   NOMINMAX              sin las macros min y max, que rompen std::min y std::max

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
