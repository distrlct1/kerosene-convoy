#include "driving_trace.h"

#include <cmath>
#include <cstdio>

namespace convoy {
namespace {

constexpr const char* kTraceHeader =
    "timestamp_ms | slot | func_or_native | target_id | req_speed | style_flags_hex | actual_speed | dist_to_target | reason\n";

} // namespace

DrivingCallRecorder::DrivingCallRecorder(size_t max_bytes, double heartbeat_interval_s)
    : max_bytes_(max_bytes > 128 ? max_bytes : 128)
    , heartbeat_interval_s_(heartbeat_interval_s >= 0.0 ? heartbeat_interval_s : 1.0) {
    last_heartbeat_s_.fill(-1e9);
}

DrivingCallRecorder::~DrivingCallRecorder() {
    if (file_.is_open()) {
        file_.close();
    }
}

void DrivingCallRecorder::set_path(const std::string& path) {
    if (path_ == path) return;
    if (file_.is_open()) {
        file_.close();
    }
    path_ = path;
    bytes_written_ = 0;
    if (enabled_) {
        needs_truncate_ = true;
    }
}

void DrivingCallRecorder::set_enabled(bool enabled) {
    if (enabled == enabled_) return;
    enabled_ = enabled;
    if (!enabled_) {
        if (file_.is_open()) {
            file_.close();
        }
        return;
    }
    needs_truncate_ = true;
    bytes_written_ = 0;
    lines_written_ = 0;
    for (auto& s : last_calls_) s = SlotState{};
    last_heartbeat_s_.fill(-1e9);
}

bool DrivingCallRecorder::ensure_open_for_line(size_t next_line_len) {
    if (!enabled_ || path_.empty()) return false;
    const size_t header_len = std::char_traits<char>::length(kTraceHeader);
    const bool rotate = needs_truncate_ || !file_.is_open() || (bytes_written_ + next_line_len > max_bytes_);
    if (!rotate) return true;

    if (file_.is_open()) {
        file_.close();
    }
    file_.open(path_, std::ios::binary | std::ios::trunc);
    if (!file_) return false;
    file_.write(kTraceHeader, static_cast<std::streamsize>(header_len));
    bytes_written_ = header_len;
    needs_truncate_ = false;
    return file_.good();
}

bool DrivingCallRecorder::write_line(
    double now_s,
    int slot,
    const char* func_or_native,
    uint64_t target_id,
    float req_speed,
    uint32_t style_flags,
    float actual_speed,
    float dist_to_target,
    const char* reason) {

    const long long timestamp_ms = static_cast<long long>(now_s * 1000.0);
    const char* fn = func_or_native ? func_or_native : "UNKNOWN";
    const char* rs = reason ? reason : "";
    char buf[384] = {};
    const int n = std::snprintf(
        buf, sizeof(buf),
        "%lld | %d | %s | 0x%llX | %.2f | 0x%08X | %.2f | %.2f | %s\n",
        timestamp_ms,
        slot,
        fn,
        static_cast<unsigned long long>(target_id),
        req_speed,
        style_flags,
        actual_speed,
        dist_to_target,
        rs);
    if (n <= 0) return false;
    const size_t line_len = static_cast<size_t>(n < static_cast<int>(sizeof(buf)) ? n : static_cast<int>(sizeof(buf) - 1));
    if (!ensure_open_for_line(line_len)) return false;

    file_.write(buf, static_cast<std::streamsize>(line_len));
    file_.flush();
    if (!file_) return false;
    bytes_written_ += line_len;
    ++lines_written_;
    return true;
}

bool DrivingCallRecorder::record_call(
    double now_s,
    int slot,
    const char* func_or_native,
    uint64_t target_id,
    float req_speed,
    uint32_t style_flags,
    float actual_speed,
    float dist_to_target,
    const char* reason) {

    if (!enabled_ || path_.empty()) return false;
    const char* fn = func_or_native ? func_or_native : "UNKNOWN";
    const char* rs = reason ? reason : "";

    if (slot >= 0 && slot < kTrackedSlots) {
        SlotState& st = last_calls_[slot];
        const bool same = st.valid &&
            st.func_or_native == fn &&
            st.target_id == target_id &&
            st.style_flags == style_flags &&
            st.reason == rs &&
            std::fabs(req_speed - st.req_speed) <= 0.05f;
        if (same && (now_s - st.last_call_s) < heartbeat_interval_s_) {
            return false;
        }
        st.valid = true;
        st.func_or_native = fn;
        st.target_id = target_id;
        st.req_speed = req_speed;
        st.style_flags = style_flags;
        st.reason = rs;
        st.last_call_s = now_s;
    }

    return write_line(now_s, slot, fn, target_id, req_speed, style_flags, actual_speed, dist_to_target, rs);
}

bool DrivingCallRecorder::maybe_heartbeat(
    double now_s,
    int slot,
    uint64_t target_id,
    float req_speed,
    uint32_t style_flags,
    float actual_speed,
    float dist_to_target,
    const char* reason) {

    if (!enabled_ || path_.empty()) return false;
    if (slot >= 0 && slot < kTrackedSlots) {
        if ((now_s - last_heartbeat_s_[slot]) < heartbeat_interval_s_) {
            return false;
        }
        last_heartbeat_s_[slot] = now_s;
    }
    return write_line(now_s, slot, "HEARTBEAT", target_id, req_speed, style_flags, actual_speed, dist_to_target, reason);
}

} // namespace convoy
