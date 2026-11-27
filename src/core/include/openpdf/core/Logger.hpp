#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace openpdf::core {

enum class LogLevel {
    Trace,
    Debug,
    Info,
    Warning,
    Error
};

class ILogSink {
public:
    virtual ~ILogSink() = default;
    virtual void write(LogLevel level, std::string_view category, std::string_view message) = 0;
};

class Logger {
public:
    Logger() = default;

    void addSink(std::shared_ptr<ILogSink> sink);
    void setMinLevel(LogLevel level) noexcept;
    [[nodiscard]] LogLevel minLevel() const noexcept;

    void log(LogLevel level, std::string_view category, std::string_view message) const;

    void info(std::string_view category, std::string_view message) const {
        log(LogLevel::Info, category, message);
    }
    void warn(std::string_view category, std::string_view message) const {
        log(LogLevel::Warning, category, message);
    }
    void error(std::string_view category, std::string_view message) const {
        log(LogLevel::Error, category, message);
    }
    void debug(std::string_view category, std::string_view message) const {
        log(LogLevel::Debug, category, message);
    }

private:
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<ILogSink>> sinks_;
    LogLevel minLevel_{LogLevel::Info};
};

} // namespace openpdf::core
