#pragma once

#include <string>
#include <deque>
#include <mutex>
#include <chrono>

enum class LogLevel {
    LOG_INFO,
    LOG_WARN,
    LOG_ERROR
};

struct LogEntry {
    std::chrono::system_clock::time_point timestamp;
    LogLevel level;
    std::string message;

    // 获取格式化的时间字符串
    std::string getTimeString() const;

    // 获取级别字符串
    const char* getLevelString() const;
};

class LogBuffer {
public:
    LogBuffer(size_t max_entries = 1000);

    // 添加日志
    void addLog(LogLevel level, const std::string& msg);
    void info(const std::string& msg);
    void warn(const std::string& msg);
    void error(const std::string& msg);

    // 获取日志（线程安全）
    std::deque<LogEntry> getLogs() const;

    // 清空日志
    void clear();

    // 设置最大条目数
    void setMaxEntries(size_t max);

    // 获取日志数量
    size_t size() const;

private:
    std::deque<LogEntry> logs_;
    size_t max_entries_;
    mutable std::mutex mutex_;
};
