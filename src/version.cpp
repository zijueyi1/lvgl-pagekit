/*
 * version.cpp - build identity of the kernel
 *
 * Responsibility: return the version string CMake stamped in, plus a compile
 * stamp. Does not: log, format, or validate anything.
 * Called by: demo startup and the firmware splash path.
 * Context: pure constant data; no allocation, safe from any context.
 *
 * Measured: 0 bytes of heap, 2 pointers of rodata.
 */
#include "pagekit/version.h"

#ifndef PAGEKIT_VERSION
#define PAGEKIT_VERSION "0.0.0-unstamped"
#endif

namespace pagekit {

const char* version()
{
    return PAGEKIT_VERSION;
}

const char* build_stamp()
{
    return __DATE__ " " __TIME__;
}

}  // namespace pagekit
