#pragma once

#include <array>
#include <cstdint>
#include <fstream>
#include <string>

namespace convoy {

// Toggleable, throttled single-line call recorder for driving AI diagnostics.
class DrivingCallRecorder {
public:
    static constexpr int kTrackedSlots = 6;

    explicit DrivingCallRecorder(size_t max_bytes = 512 * 1024, double heartbeat_interval_s = 1.0);
    ~DrivingCallRecorder();

    void set_path(const std::string& path);
    void set_enabled(bool enabled);

    bool enabled() const noexcept { return enabled_; }
    const std::string& path() const noexcept { return path_; }
    uint64_t lines_written() const noexcept { return lines_written_; }
    size_t bytes_written() const noexcept { return bytes_written_; }

    bool record_call(
        double now_s,
        int slot,
        const char* func_or_native,
        uint64_t target_id,
        float req_speed,
        uint32_t style_flags,
        float actual_speed,
        float dist_to_target,
        const char* reason);

    bool maybe_heartbeat(
        double now_s,
        int slot,
        uint64_t target_id,
        float req_speed,
        uint32_t style_flags,
        float actual_speed,
        float dist_to_target,
        const char* reason);

private:
    struct SlotState {
        bool valid = false;
        std::string func_or_native;
        uint64_t target_id = 0;
        float req_speed = 0.0f;
        uint32_t style_flags = 0;
        std::string reason;
        double last_call_s = -1e9;
    };

    bool write_line(
        double now_s,
        int slot,
        const char* func_or_native,
        uint64_t target_id,
        float req_speed,
        uint32_t style_flags,
        float actual_speed,
        float dist_to_target,
        const char* reason);
    bool ensure_open_for_line(size_t next_line_len);

    size_t max_bytes_;
    double heartbeat_interval_s_;
    std::string path_;
    bool enabled_ = false;
    bool needs_truncate_ = false;
    std::ofstream file_;
    size_t bytes_written_ = 0;
    uint64_t lines_written_ = 0;
    std::array<SlotState, kTrackedSlots> last_calls_{};
    std::array<double, kTrackedSlots> last_heartbeat_s_{};
};

} // namespace convoy
