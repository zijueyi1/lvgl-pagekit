/*
 * pagekit/trace.h - structured tracing
 *
 * Responsibility: emit one line per event, in a fixed machine-readable shape:
 *
 *     [000012.345] I route.push name=stats depth=2 snapshot=0x16b:4
 *      ^uptime     ^level ^event key          ^field list
 *
 * Does not: buffer, format for humans, or know anything about pages. A sink can
 * take the lines (the demo shell paints the last few on screen), otherwise they go
 * to stdout.
 * Called by: every kernel translation unit.
 * Context: LVGL thread. Not reentrant-safe against itself; a sink must not log.
 *
 * Why key=value and not sentences: a sentence has to be parsed by a human and
 * grepped by luck; a field list can be filtered by key, diffed between builds, and
 * counted. It also means a log line from this kernel cannot be confused with a log
 * line from anything that prints prose.
 *
 * Three levels of control:
 *   1. compile time - PAGEKIT_TRACE_LEVEL drops whole levels from the image
 *   2. run time     - trace_set_level() and trace_set_mask() per module
 *   3. sink         - trace_set_sink() redirects the surviving lines
 */
#ifndef PAGEKIT_TRACE_H
#define PAGEKIT_TRACE_H

#include <cstdint>

namespace pagekit {

/* Compile-time floor. 0=off, 1=error, 2=warn, 3=info, 4=debug, 5=verbose.
 * A production image is built with 2; the demo runs at 5. */
#ifndef PAGEKIT_TRACE_LEVEL
#define PAGEKIT_TRACE_LEVEL 3
#endif

enum class TraceLevel : uint8_t {
    Off = 0,
    Error = 1,
    Warn = 2,
    Info = 3,
    Debug = 4,
    Verbose = 5,
};

/* Modules are separable at run time by a bit mask, so a demo can show the router
 * without the registry and the support call can ask for the opposite. */
enum class TraceModule : uint8_t {
    Registry = 0,
    Router = 1,
    Lifecycle = 2,
    Gesture = 3,
    Transition = 4,
    Snapshot = 5,
    Bus = 6,
    Count = 7,
};

constexpr uint8_t level_value(TraceLevel level)
{
    return static_cast<uint8_t>(level);
}

/* Bits for trace_set_mask(). */
inline constexpr uint32_t kTraceModuleAll = 0xFFFFFFFFu;

constexpr uint32_t module_bit(TraceModule module)
{
    return 1u << static_cast<uint8_t>(module);
}

const char* trace_level_tag(TraceLevel level);
const char* trace_module_name(TraceModule module);

void trace_set_level(TraceLevel level);
TraceLevel trace_level();

void trace_set_mask(uint32_t mask);
uint32_t trace_mask();

/* Uptime source, in milliseconds. Without one the timestamp column reads
 * 000000.000 - a build that forgot to attach a clock is obvious at a glance. */
void trace_attach_clock(uint32_t (*now_ms)());

/* Redirect the finished lines. `sink` receives the whole line without the trailing
 * newline; passing null restores stdout. */
void trace_set_sink(void (*sink)(const char* line, void* user), void* user);

/* The single emitter. Prefer the macros below. */
void trace_emit(TraceLevel level, TraceModule module, const char* event,
                const char* format, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 4, 5)))
#endif
    ;

}  // namespace pagekit

/* Log shape convention: NAV_LOGI(Module, "event.key", "field=%d field2=%s", ...).
 * The event key is never a sentence: it is the third component of a dotted path,
 * so a log search for `route.push` finds every push of every page. */
#define NAV_LOG_AT(level_tag, module, event, ...)                                  \
    do {                                                                            \
        if constexpr (PAGEKIT_TRACE_LEVEL >= ::pagekit::level_value(level_tag)) {   \
            ::pagekit::trace_emit(level_tag, module, event, __VA_ARGS__);           \
        }                                                                           \
    } while (0)

#define NAV_LOGE(module, event, ...) \
    NAV_LOG_AT(::pagekit::TraceLevel::Error, module, event, __VA_ARGS__)
#define NAV_LOGW(module, event, ...) \
    NAV_LOG_AT(::pagekit::TraceLevel::Warn, module, event, __VA_ARGS__)
#define NAV_LOGI(module, event, ...) \
    NAV_LOG_AT(::pagekit::TraceLevel::Info, module, event, __VA_ARGS__)
#define NAV_LOGD(module, event, ...) \
    NAV_LOG_AT(::pagekit::TraceLevel::Debug, module, event, __VA_ARGS__)
#define NAV_LOGV(module, event, ...) \
    NAV_LOG_AT(::pagekit::TraceLevel::Verbose, module, event, __VA_ARGS__)

#endif /* PAGEKIT_TRACE_H */
