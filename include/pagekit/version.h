/*
 * pagekit/version.h - build identity of the kernel
 *
 * Responsibility: expose the version string stamped in at configure time.
 * Does not: parse it, compare it, or log it - callers decide where it appears.
 * Called by: demos and firmware startup code (first log line).
 * Context: constant data, safe from any context.
 */
#ifndef PAGEKIT_VERSION_H
#define PAGEKIT_VERSION_H

namespace pagekit {

/* Version as stamped by CMake: a git describe value when the tree is a
 * checkout, the CMake project version otherwise. Never null, never empty. */
const char* version();

/* Compile timestamp. Useful when a board is flashed from a stale build tree and
 * `version()` alone cannot tell two builds of the same commit apart. */
const char* build_stamp();

}  // namespace pagekit

#endif /* PAGEKIT_VERSION_H */
