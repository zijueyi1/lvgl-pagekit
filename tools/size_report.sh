#!/bin/sh
# Report the code size of each link unit for one build preset.
#
# Usage:
#   tools/size_report.sh [preset]      # default: host-sdl
#
# Why per-object sums instead of the executable's size: the host binary is Mach-O
# and carries DWARF in __TEXT, so `size pagekit-sdl` measures debug info as much as
# code. Summing __TEXT of the object files answers the question that matters -
# "how much code does the kernel itself add" - and stays comparable across commits.
#
# On the board preset the same script uses arm-none-eabi-size to track archive code
# and initialized-data footprint across revisions. That preset needs a cross
# toolchain, so on a machine without one the ARM section says so instead of guessing.
set -eu

preset=${1:-host-sdl}
build="build/$preset"
root=$(cd "$(dirname "$0")/.." && pwd)
bin="$root/$build/demos/sdl480x320/pagekit-sdl"

if [ ! -d "$root/$build" ]; then
    echo "no build tree at $build - run: cmake --preset $preset && cmake --build --preset $preset" >&2
    exit 2
fi

text_sum() {
    # $@ = object files or archives; prints the summed __TEXT bytes
    size "$@" 2>/dev/null | awk 'NF >= 2 && $1 ~ /^[0-9]+$/ {total += $1} END {print total + 0}'
}

report() {
    awk -v label="$1" -v bytes="$2" 'BEGIN { printf "%-34s %10d %8.1f\n", label, bytes, bytes / 1024 }'
}

printf 'preset: %s\n' "$preset"
printf '%-34s %10s %8s\n' 'link unit' '__TEXT' 'KiB'

if [ "$preset" = "host-sdl" ] || [ "$preset" = "host-sdl-release" ] || [ "$preset" = "host-sdl-asan" ]; then
    kernel=$(text_sum "$root/$build/libpagekit.a")
    demos=$(text_sum "$root/$build/demos/sdl480x320/CMakeFiles/pagekit-sdl.dir"/*.o)
    lvgl=$(text_sum "$root/$build/liblvgl.a")

    report 'pagekit (navigation kernel)' "$kernel"
    report 'demo shell (main + host + pages)' "$demos"
    report 'lvgl (all objects, unfiltered)' "$lvgl"
    report 'sum' "$((kernel + demos + lvgl))"

    if [ -f "$bin" ]; then
        report 'executable on disk (incl. DWARF)' "$(wc -c < "$bin" | tr -d ' ')"
    fi
    echo
    echo "note: lvgl is linked whole by this build; a product would enable only the"
    echo "      widgets it uses and link with --gc-sections."
else
    if command -v arm-none-eabi-size >/dev/null 2>&1; then
        # -t gives the library totals; without it, size prints one line per member
        # and reading line 2 reports whichever object happened to be first.
        for artifact in "$root/$build"/*.elf "$root/$build"/*.a; do
            [ -e "$artifact" ] || continue
            totals=$(arm-none-eabi-size -t "$artifact" | awk '/TOTALS/ {print $1 + $2}')
            printf '%-34s %10s %8s\n' "$(basename "$artifact") (text+data)" "$totals" \
                "$(awk -v b="$totals" 'BEGIN {printf "%.1f", b / 1024}')"
        done
        echo
        echo "note: text+data of the archives, before linking. .bss is data that costs"
        echo "      RAM on boot, not flash; track text+data to watch flash footprint growth."
    else
        echo "arm-none-eabi-size not found: no board-size numbers on this machine."
        echo "The preset is configuration only until a cross toolchain is installed."
    fi
fi
