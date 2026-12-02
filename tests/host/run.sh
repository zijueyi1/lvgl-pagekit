#!/bin/sh
# Compile and run the standalone host behavioral test suite against the real
# production src/*.cpp files and minimal LVGL stubs under tests/host/stubs/.
set -eu

root=$(cd "$(dirname "$0")/../.." && pwd)
cxx=${CXX:-c++}
tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/pagekit-host-test.XXXXXX")
trap 'rm -rf "$tmpdir"' EXIT

# shellcheck disable=SC2086
"$cxx" \
    -std=c++17 \
    -Wall \
    -Wextra \
    -Werror \
    -O2 \
    ${CXXFLAGS:-} \
    -I"$root/tests/host/stubs" \
    -I"$root/include" \
    "$root/src/version.cpp" \
    "$root/src/nav_registry.cpp" \
    "$root/src/nav_router.cpp" \
    "$root/src/nav_lifecycle.cpp" \
    "$root/src/nav_gesture.cpp" \
    "$root/src/nav_transition.cpp" \
    "$root/src/nav_snapshot.cpp" \
    "$root/src/nav_trace.cpp" \
    "$root/tests/host/stubs/lvgl_stub.cpp" \
    "$root/tests/host/test_pagekit.cpp" \
    -o "$tmpdir/test_pagekit"

"$tmpdir/test_pagekit"
