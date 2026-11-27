#include "openpdf/core/Logger.hpp"

namespace openpdf::core {

void Logger::addSink(std::shared_ptr<ILogSink> sink) {
    if (!sink) return;
    std::lock_guard lock(mutex_);
    sinks_.push_back(std::move(sink));
}

void Logger::setMinLevel(LogLevel level) noexcept {
    std::lock_guard lock(mutex_);
    minLevel_ = level;
}

LogLevel Logger::minLevel() const noexcept {
    std::lock_guard lock(mutex_);
    return minLevel_;
}

void Logger::log(LogLevel level, std::string_view category, std::string_view message) const {
    std::lock_guard lock(mutex_);
    if (static_cast<int>(level) < static_cast<int>(minLevel_)) {
        return;
    }
    for (const auto& sink : sinks_) {
        if (sink) {
            sink->write(level, category, message);
        }
    }
}

} // namespace openpdf::core
