#pragma once

#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

// spdlog provides the formatting and file/console sinks. We add our own sink so
// the GUI can render the same log stream inside an ImGui panel.
#include <spdlog/spdlog.h>

namespace lotus {

enum class LogLevel { Trace, Debug, Info, Warn, Error, Critical };

/// A single formatted log record, retained for on-screen display.
struct LogEntry {
    LogLevel level = LogLevel::Info;
    std::string timestamp; ///< "HH:MM:SS.mmm"
    std::string message;
};

/// Thread-safe, bounded ring buffer of recent log entries.
///
/// The logging thread(s) push here; the GUI thread reads a snapshot each frame.
class LogBuffer {
public:
    void push(LogEntry entry);
    [[nodiscard]] std::vector<LogEntry> snapshot() const;
    void clear();
    [[nodiscard]] std::size_t size() const;

private:
    mutable std::mutex mutex_;
    std::deque<LogEntry> entries_;
    std::size_t capacity_ = 5000;
};

/// Process-wide logging facade over spdlog.
class Logger {
public:
    /// Set up sinks: colored console, a rotating file in `logDir`, and the
    /// in-memory GUI buffer. Safe to call once at start-up.
    static void init(const std::filesystem::path& logDir, bool verbose = false);
    static void shutdown();

    /// The buffer the GUI reads from.
    static LogBuffer& buffer();
};

} // namespace lotus

// Convenience macros so call sites read `LOTUS_INFO("opened pid {}", pid)`.
#define LOTUS_TRACE(...) SPDLOG_TRACE(__VA_ARGS__)
#define LOTUS_DEBUG(...) SPDLOG_DEBUG(__VA_ARGS__)
#define LOTUS_INFO(...) SPDLOG_INFO(__VA_ARGS__)
#define LOTUS_WARN(...) SPDLOG_WARN(__VA_ARGS__)
#define LOTUS_ERROR(...) SPDLOG_ERROR(__VA_ARGS__)
#define LOTUS_CRITICAL(...) SPDLOG_CRITICAL(__VA_ARGS__)
