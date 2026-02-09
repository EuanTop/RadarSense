#include "log_buffer.h"
#include <iomanip>
#include <sstream>

std::string LogEntry::getTimeString() const {
    auto time_t = std::chrono::system_clock::to_time_t(timestamp);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        timestamp.time_since_epoch()) % 1000;

    std::tm tm_buf;
#ifdef _WIN32
    localtime_s(&tm_buf, &time_t);
#else
    localtime_r(&time_t, &tm_buf);
#endif

    std::ostringstream oss;
    oss << std::put_time(&tm_buf, "%H:%M:%S");
    return oss.str();
}

const char* LogEntry::getLevelString() const {
    switch (level) {
        case LogLevel::LOG_INFO:  return "INFO";
        case LogLevel::LOG_WARN:  return "WARN";
        case LogLevel::LOG_ERROR: return "ERROR";
        default: return "UNKNOWN";
    }
}

LogBuffer::LogBuffer(size_t max_entries)
    : max_entries_(max_entries) {}

void LogBuffer::addLog(LogLevel level, const std::string& msg) {
    std::lock_guard<std::mutex> lock(mutex_);

    LogEntry entry;
    entry.timestamp = std::chrono::system_clock::now();
    entry.level = level;
    entry.message = msg;

    logs_.push_back(std::move(entry));

    // 超过最大条目数时删除最旧的
    while (logs_.size() > max_entries_) {
        logs_.pop_front();
    }
}

void LogBuffer::info(const std::string& msg) {
    addLog(LogLevel::LOG_INFO, msg);
}

void LogBuffer::warn(const std::string& msg) {
    addLog(LogLevel::LOG_WARN, msg);
}

void LogBuffer::error(const std::string& msg) {
    addLog(LogLevel::LOG_ERROR, msg);
}

std::deque<LogEntry> LogBuffer::getLogs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return logs_;
}

void LogBuffer::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    logs_.clear();
}

void LogBuffer::setMaxEntries(size_t max) {
    std::lock_guard<std::mutex> lock(mutex_);
    max_entries_ = max;

    while (logs_.size() > max_entries_) {
        logs_.pop_front();
    }
}

size_t LogBuffer::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return logs_.size();
}
