/*
 * nav_trace.cpp - the only place that knows what a log line looks like
 *
 * Responsibility: filter, timestamp, prefix and hand a finished line to the sink.
 * Does not: decide what is worth logging (call sites do), or own any state beyond
 * the filter settings.
 * Called by: trace_emit() from the macros in trace.h.
 * Context: LVGL thread. The sink runs inside the emitting call, so it must not
 * call back into tracing; keeping that rule makes the demo overlay possible
 * without a queue.
 *
 * Line budget: 256 bytes. A longer line is truncated and marked with '...', because
 * a truncated log line is still evidence and a dropped one is not. The demo shell's
 * tightest line - a snapshot copy with two pointers and a size - measures 78
 * characters, so truncation is a symptom of a bug, not of a talkative module.
 */
#include "pagekit/trace.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace pagekit {
namespace {

constexpr std::size_t kLineBytes = 256;

TraceLevel g_level = TraceLevel::Info;
uint32_t g_mask = kTraceModuleAll;
uint32_t (*g_clock)() = nullptr;
void (*g_sink)(const char* line, void* user) = nullptr;
void* g_sink_user = nullptr;

char level_tag(TraceLevel level)
{
    switch (level) {
    case TraceLevel::Error:
        return 'E';
    case TraceLevel::Warn:
        return 'W';
    case TraceLevel::Info:
        return 'I';
    case TraceLevel::Debug:
        return 'D';
    case TraceLevel::Verbose:
        return 'V';
    case TraceLevel::Off:
    default:
        return '-';
    }
}

const char* level_name(TraceLevel level)
{
    switch (level) {
    case TraceLevel::Error:
        return "error";
    case TraceLevel::Warn:
        return "warn";
    case TraceLevel::Info:
        return "info";
    case TraceLevel::Debug:
        return "debug";
    case TraceLevel::Verbose:
        return "verbose";
    case TraceLevel::Off:
    default:
        return "off";
    }
}

}  // namespace

const char* trace_level_tag(TraceLevel level)
{
    return level_name(level);
}

const char* trace_module_name(TraceModule module)
{
    switch (module) {
    case TraceModule::Registry:
        return "nav";
    case TraceModule::Router:
        return "route";
    case TraceModule::Lifecycle:
        return "phase";
    case TraceModule::Gesture:
        return "drag";
    case TraceModule::Transition:
        return "anim";
    case TraceModule::Snapshot:
        return "snap";
    case TraceModule::Bus:
        return "bus";
    case TraceModule::Count:
    default:
        return "misc";
    }
}

void trace_set_level(TraceLevel level)
{
    g_level = level;
}

TraceLevel trace_level()
{
    return g_level;
}

void trace_set_mask(uint32_t mask)
{
    g_mask = mask;
}

uint32_t trace_mask()
{
    return g_mask;
}

void trace_attach_clock(uint32_t (*now_ms)())
{
    g_clock = now_ms;
}

void trace_set_sink(void (*sink)(const char* line, void* user), void* user)
{
    g_sink = sink;
    g_sink_user = user;
}

void trace_emit(TraceLevel level, TraceModule module, const char* event,
                const char* format, ...)
{
    if (level_value(level) > level_value(g_level)) {
        return;
    }
    if ((module_bit(module) & g_mask) == 0) {
        return;
    }

    const uint32_t now = g_clock != nullptr ? g_clock() : 0u;

    char line[kLineBytes];
    const int prefix = std::snprintf(line, sizeof(line), "[%06u.%03u] %c %s.%s ",
                                     static_cast<unsigned>(now / 1000u),
                                     static_cast<unsigned>(now % 1000u), level_tag(level),
                                     trace_module_name(module),
                                     event != nullptr ? event : "event");
    if (prefix < 0) {
        return;
    }

    std::size_t used = static_cast<std::size_t>(prefix);
    if (used >= sizeof(line) - 1) {
        used = sizeof(line) - 1;
    }

    if (format != nullptr) {
        va_list args;
        va_start(args, format);
        const int written = std::vsnprintf(line + used, sizeof(line) - used, format, args);
        va_end(args);
        if (written > 0) {
            used += static_cast<std::size_t>(written);
            if (used >= sizeof(line) - 1) {
                /* Mark the truncation instead of hiding it. */
                line[sizeof(line) - 4] = '.';
                line[sizeof(line) - 3] = '.';
                line[sizeof(line) - 2] = '.';
                line[sizeof(line) - 1] = '\0';
                used = sizeof(line) - 5;
            }
        }
    }

    if (g_sink != nullptr) {
        g_sink(line, g_sink_user);
    } else {
        std::fputs(line, stdout);
        std::fputc('\n', stdout);
    }

    if (g_clock == nullptr) {
        /* Once, on the first line: a missing clock makes every timestamp zero, and
         * a zero column is easy to read as "the tracer is broken" instead of
         * "nobody attached a clock". */
        static bool warned = false;
        if (!warned) {
            warned = true;
            if (g_sink != nullptr) {
                g_sink("[000000.000] W anim.clock cause=not_attached", g_sink_user);
            } else {
                std::fputs("[000000.000] W anim.clock cause=not_attached\n", stdout);
            }
        }
    }
}

}  // namespace pagekit
