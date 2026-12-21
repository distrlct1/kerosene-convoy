#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace convoy {

enum class LogLevel : int {
    Info = 0,
    Warning = 1,
    Error = 2,
};

struct DiagEntry {
    double timestamp_s = 0.0;
    LogLevel level = LogLevel::Info;
    std::string message;
};

// Bounded, rate-limited diagnostic ring buffer safe for ViceHook.log & UI inspection.
class Diagnostics {
public:
    using LogSink = std::function<void(LogLevel, const char*)>;

    explicit Diagnostics(size_t capacity = 128, double rate_limit_s = 2.0);

    void set_sink(LogSink sink);
    void log(LogLevel level, double now_s, const std::string& msg);
    void log_rate_limited(const std::string& key, LogLevel level, double now_s, const std::string& msg, double min_interval_s = -1.0);

    void clear();
    std::vector<DiagEntry> recent(size_t max_count = 32) const;
    uint64_t total_logged() const noexcept { return total_logged_; }
    uint64_t total_suppressed() const noexcept { return total_suppressed_; }

private:
    struct RateSlot {
        std::string key;
        double last_time_s = -1e9;
    };

    size_t capacity_;
    double default_rate_limit_s_;
    LogSink sink_;
    std::vector<DiagEntry> ring_;
    size_t write_idx_ = 0;
    size_t count_ = 0;
    std::vector<RateSlot> rate_slots_;
    uint64_t total_logged_ = 0;
    uint64_t total_suppressed_ = 0;
};

} // namespace convoy
