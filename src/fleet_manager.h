#pragma once

#include "convoy_unit.h"
#include "diagnostics.h"
#include "driving_controller.h"
#include "driving_trace.h"
#include "native_adapter.h"
#include "spawn_manager.h"

#include <array>
#include <functional>

namespace convoy {

// Owns fleet slot lifecycle: deploy, dismiss, adopt, driver removal, spawn results, and hygiene.
class FleetManager {
public:
    using NotifyFn = std::function<void(const char*)>;
    using TransitionFn = std::function<void(ConvoyUnit&, UnitState, double)>;

    FleetManager(
        INativeAdapter& adapter,
        Diagnostics& diag,
        ConvoyConfig& config,
        SpawnManager& spawner,
        DrivingCallRecorder& trace,
        DrivingController& driving);

    void set_notify_callback(NotifyFn fn);
    void notify_user(const char* msg) const;

    void advance_clock(double now_s) noexcept {
        if (now_s > last_now_s_) last_now_s_ = now_s;
    }
    double last_now_s() const noexcept { return last_now_s_; }
    bool is_deployed() const noexcept { return deployed_; }

    void deploy_all(
        std::array<ConvoyUnit, kMaxEscortSlots>& units,
        double now_s,
        const TransitionFn& transition);

    void dismiss_all(
        std::array<ConvoyUnit, kMaxEscortSlots>& units,
        double now_s,
        const TransitionFn& transition);

    void reset_all(
        std::array<ConvoyUnit, kMaxEscortSlots>& units,
        double now_s,
        const TransitionFn& transition);

    AdoptResult adopt_closest_vehicle(
        std::array<ConvoyUnit, kMaxEscortSlots>& units,
        double now_s,
        const TransitionFn& transition,
        int* out_slot_index = nullptr);

    DriverStatus get_driver_status(
        const std::array<ConvoyUnit, kMaxEscortSlots>& units,
        int slot_index) const;

    bool remove_driver(
        std::array<ConvoyUnit, kMaxEscortSlots>& units,
        int slot_index,
        double now_s,
        const TransitionFn& transition);

    void handle_spawn_result(
        std::array<ConvoyUnit, kMaxEscortSlots>& units,
        const SpawnResult& res,
        double now_s,
        const TransitionFn& transition);

    void sync_live_config(std::array<ConvoyUnit, kMaxEscortSlots>& units);
    void apply_unit_hygiene(ConvoyUnit& u, bool enable);
    void cleanup_unit_entities(ConvoyUnit& u);

    int active_unit_count(const std::array<ConvoyUnit, kMaxEscortSlots>& units) const noexcept;
    int active_guard_count(const std::array<ConvoyUnit, kMaxEscortSlots>& units) const noexcept;

private:
    ModelKey resolve_slot_vehicle_key(int slot_index, const PlayerSnapshot& player) const;
    ModelKey resolve_slot_ped_key(int slot_index, int crew_idx) const;

    INativeAdapter& adapter_;
    Diagnostics& diag_;
    ConvoyConfig& config_;
    SpawnManager& spawner_;
    DrivingCallRecorder& trace_;
    DrivingController& driving_;
    bool deployed_ = false;
    double last_now_s_ = 0.0;
    NotifyFn notify_cb_;
};

} // namespace convoy
