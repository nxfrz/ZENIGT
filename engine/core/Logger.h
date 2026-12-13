#pragma once
#include <functional>
#include <string>
#include <string_view>

namespace zenigh {

enum class LogLevel { Trace, Debug, Info, Warn, Error };

const char* ToString(LogLevel level) noexcept;

using LogSink = std::function<void(LogLevel, std::string_view)>;

// Logger global thread-safe. Par défaut : écrit sur stderr.
class Logger {
public:
    static void SetMinLevel(LogLevel level) noexcept;
    static LogLevel MinLevel() noexcept;
    // Remplace le sink. Un sink vide rétablit stderr.
    static void SetSink(LogSink sink);
    static void Write(LogLevel level, std::string_view message);

    static void Debug(std::string_view m) { Write(LogLevel::Debug, m); }
    static void Info(std::string_view m)  { Write(LogLevel::Info, m); }
    static void Warn(std::string_view m)  { Write(LogLevel::Warn, m); }
    static void Error(std::string_view m) { Write(LogLevel::Error, m); }
};

} // namespace zenigh
