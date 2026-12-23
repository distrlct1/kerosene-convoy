#pragma once

#include "convoy_unit.h"
#include "diagnostics.h"
#include "driving_trace.h"
#include "native_adapter.h"

#include <vector>
#include <cstdint>
#include <functional>

namespace convoy {

// Owns escort, follow, catch-up, chauffeur, stuck recovery, and warp driving AI.
class DrivingController {
public:
    using TransitionFn = std::function<void(ConvoyUnit&, UnitState, double)>;

    DrivingController(INativeAdapter& adapter, ConvoyConfig& config, DrivingCallRecorder& trace);

    void reset_drive_tracking(ConvoyUnit& u, double now_s) noexcept;
    void reset_traffic_mood() noexcept;
    void update_traffic_mood(
        const PlayerSnapshot& player,
        std::vector<ConvoyUnit>& units,
        double dt_s,
        double now_s,
        Diagnostics* diag = nullptr);
    TrafficMood traffic_mood() const noexcept { return traffic_mood_; }
    bool is_standstill_active() const noexcept { return standstill_active_; }
    float active_extra_gap_m() const noexcept;
    float effective_companion_chase_distance_m() const noexcept;
    void clear_pack_order() noexcept;
    void update_pack_order(
        const PlayerSnapshot& player,
        const std::vector<ConvoyUnit>& units,
        double now_s);
    const std::vector<int>& pack_order() const noexcept { return pack_order_; }
    double last_pack_swap_s() const noexcept { return last_pack_swap_s_; }
    uint32_t resolve_driving_style() const noexcept;
    int resolve_escort_mode(int slot_index) const noexcept;
    EntityRef resolve_escort_target(
        int slot_index,
        const PlayerSnapshot& player,
        const std::vector<ConvoyUnit>& units) const;
    EntityRef resolve_follow_target_ped(
        int slot_index,
        const PlayerSnapshot& player,
        const std::vector<ConvoyUnit>& units) const;
    void stop_companion_chase(ConvoyUnit& u, double now_s);
    void update_companion_chase_distance(std::vector<ConvoyUnit>& units);
    bool is_drive_task_ended(const ConvoyUnit& u) const;

    void refresh_vehicle_escort(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        const std::vector<ConvoyUnit>& units,
        double now_s);
    void relink_downstream_slots(
        int removed_slot,
        std::vector<ConvoyUnit>& units,
        double now_s);

    void tick_escorting(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        const std::vector<ConvoyUnit>& units,
        const Vec3& unit_pos,
        bool has_threat,
        double dt_s,
        double now_s,
        const TransitionFn& transition);

    void tick_chauffeur(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        const Vec3& unit_pos,
        double now_s,
        const TransitionFn& transition);

    void tick_stuck_recovery(
        ConvoyUnit& u,
        double now_s,
        const TransitionFn& transition);

    void tick_catchup_warp(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        double now_s,
        const TransitionFn& transition);

private:
    INativeAdapter& adapter_;
    ConvoyConfig& config_;
    DrivingCallRecorder& trace_;
    std::vector<int> pack_order_;
    double last_pack_swap_s_ = -10.0;
    TrafficMood traffic_mood_ = TrafficMood::Calm;
    bool standstill_active_ = false;
    double standstill_timer_s_ = 0.0;
    double calm_dwell_timer_s_ = 0.0;
    bool has_prev_player_heading_ = false;
    float prev_player_heading_rad_ = 0.0f;
    int last_weave_yaw_sign_ = 0;
    double last_weave_yaw_time_s_ = -100.0;
    double last_weave_reversal_s_ = -100.0;
};

} // namespace convoy
