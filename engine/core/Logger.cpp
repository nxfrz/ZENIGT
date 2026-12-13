#include "core/Logger.h"
#include <atomic>
#include <cstdio>
#include <mutex>
#include <utility>

namespace zenigh {
namespace {
std::mutex g_mutex;
LogSink g_sink;
std::atomic<LogLevel> g_min{LogLevel::Info};
}

const char* ToString(LogLevel l) noexcept {
    switch (l) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Error: return "ERROR";
    }
    return "?";
}

void Logger::SetMinLevel(LogLevel l) noexcept { g_min = l; }
LogLevel Logger::MinLevel() noexcept { return g_min; }

void Logger::SetSink(LogSink sink) {
    std::lock_guard lock(g_mutex);
    g_sink = std::move(sink);
}

void Logger::Write(LogLevel level, std::string_view message) {
    if (level < g_min.load()) return;
    std::lock_guard lock(g_mutex);
    if (g_sink) { g_sink(level, message); return; }
    std::fprintf(stderr, "[%s] %.*s\n", ToString(level),
                 static_cast<int>(message.size()), message.data());
}

} // namespace zenigh
