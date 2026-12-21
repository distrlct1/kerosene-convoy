#include "diagnostics.h"

namespace convoy {

Diagnostics::Diagnostics(size_t capacity, double rate_limit_s)
    : capacity_(capacity > 0 ? capacity : 64)
    , default_rate_limit_s_(rate_limit_s >= 0.0 ? rate_limit_s : 2.0) {
    ring_.resize(capacity_);
}

void Diagnostics::set_sink(LogSink sink) {
    sink_ = std::move(sink);
}

void Diagnostics::log(LogLevel level, double now_s, const std::string& msg) {
    ring_[write_idx_] = DiagEntry{now_s, level, msg};
    write_idx_ = (write_idx_ + 1) % capacity_;
    if (count_ < capacity_) ++count_;
    ++total_logged_;

    if (sink_) {
        sink_(level, msg.c_str());
    }
}

void Diagnostics::log_rate_limited(
    const std::string& key,
    LogLevel level,
    double now_s,
    const std::string& msg,
    double min_interval_s) {

    const double interval = (min_interval_s >= 0.0) ? min_interval_s : default_rate_limit_s_;

    for (auto& slot : rate_slots_) {
        if (slot.key == key) {
            if ((now_s - slot.last_time_s) < interval) {
                ++total_suppressed_;
                return;
            }
            slot.last_time_s = now_s;
            log(level, now_s, msg);
            return;
        }
    }

    if (rate_slots_.size() < 64) {
        rate_slots_.push_back(RateSlot{key, now_s});
    }
    log(level, now_s, msg);
}

void Diagnostics::clear() {
    write_idx_ = 0;
    count_ = 0;
    rate_slots_.clear();
}

std::vector<DiagEntry> Diagnostics::recent(size_t max_count) const {
    std::vector<DiagEntry> out;
    const size_t n = (max_count < count_) ? max_count : count_;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const size_t idx = (write_idx_ + capacity_ - 1 - i) % capacity_;
        out.push_back(ring_[idx]);
    }
    return out;
}

} // namespace convoy
