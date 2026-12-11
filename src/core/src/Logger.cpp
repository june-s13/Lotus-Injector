#include "lotus/core/Logger.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <memory>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

namespace lotus {
namespace {

LogBuffer g_buffer;

LogLevel toLotusLevel(spdlog::level::level_enum level) {
    switch (level) {
        case spdlog::level::trace:
            return LogLevel::Trace;
        case spdlog::level::debug:
            return LogLevel::Debug;
        case spdlog::level::info:
            return LogLevel::Info;
        case spdlog::level::warn:
            return LogLevel::Warn;
        case spdlog::level::err:
            return LogLevel::Error;
        case spdlog::level::critical:
            return LogLevel::Critical;
        default:
            return LogLevel::Info;
    }
}

/// spdlog sink that forwards every record into the GUI ring buffer.
template <typename Mutex>
class BufferSink : public spdlog::sinks::base_sink<Mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t formatted;
        this->formatter_->format(msg, formatted);

        // Separate a short timestamp from the message body for colored display.
        LogEntry entry;
        entry.level = toLotusLevel(msg.level);

        const auto now = std::chrono::system_clock::to_time_t(msg.time);
        std::tm tm{};
        ::localtime_s(&tm, &now);
        const auto millis =
            std::chrono::duration_cast<std::chrono::milliseconds>(msg.time.time_since_epoch())
                .count() %
            1000;
        char ts[16];
        std::snprintf(ts,
                      sizeof(ts),
                      "%02d:%02d:%02d.%03lld",
                      tm.tm_hour,
                      tm.tm_min,
                      tm.tm_sec,
                      static_cast<long long>(millis));
        entry.timestamp = ts;
        entry.message.assign(msg.payload.data(), msg.payload.size());

        g_buffer.push(std::move(entry));
    }

    void flush_() override {}
};

} // namespace

// ---------------------------------------------------------------------------
// LogBuffer
// ---------------------------------------------------------------------------
void LogBuffer::push(LogEntry entry) {
    std::lock_guard lock(mutex_);
    entries_.push_back(std::move(entry));
    while (entries_.size() > capacity_) {
        entries_.pop_front();
    }
}

std::vector<LogEntry> LogBuffer::snapshot() const {
    std::lock_guard lock(mutex_);
    return {entries_.begin(), entries_.end()};
}

void LogBuffer::clear() {
    std::lock_guard lock(mutex_);
    entries_.clear();
}

std::size_t LogBuffer::size() const {
    std::lock_guard lock(mutex_);
    return entries_.size();
}

// ---------------------------------------------------------------------------
// Logger
// ---------------------------------------------------------------------------
void Logger::init(const std::filesystem::path& logDir, bool verbose) {
    std::error_code ec;
    std::filesystem::create_directories(logDir, ec);

    std::vector<spdlog::sink_ptr> sinks;
    sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());

    const auto logFile = (logDir / "lotus.log").string();
    sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
        logFile, 2 * 1024 * 1024, 3)); // 2 MiB x 3 files

    sinks.push_back(std::make_shared<BufferSink<std::mutex>>());

    auto logger = std::make_shared<spdlog::logger>("lotus", sinks.begin(), sinks.end());
    logger->set_level(verbose ? spdlog::level::trace : spdlog::level::info);
    logger->set_pattern("[%H:%M:%S.%e] [%^%l%$] %v");
    logger->flush_on(spdlog::level::warn);

    spdlog::set_default_logger(logger);
    spdlog::flush_every(std::chrono::seconds(2));
}

void Logger::shutdown() {
    spdlog::shutdown();
}

LogBuffer& Logger::buffer() {
    return g_buffer;
}

} // namespace lotus
