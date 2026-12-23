#pragma once

#include "convoy_unit.h"
#include "diagnostics.h"
#include "driving_controller.h"
#include "driving_trace.h"
#include "native_adapter.h"

#include <functional>
#include <vector>

namespace convoy {

// Owns threat scanning, ROE filtering, combat/drive-by, on-foot follow, and tactical orders.
class CombatController {
public:
    using TransitionFn = std::function<void(ConvoyUnit&, UnitState, double)>;

    CombatController(
        INativeAdapter& adapter,
        Diagnostics& diag,
        ConvoyConfig& config,
        DrivingCallRecorder& trace,
        DrivingController& driving);

    void clear_marked_target() noexcept {
        marked_target_ = EntityRef{};
        last_engaged_threat_ = EntityRef{};
        last_wanted_level_ = -1;
    }
    EntityRef evaluate_threat(const Vec3& unit_pos) const;
    EntityRef evaluate_threat(
        const Vec3& unit_pos,
        const std::vector<ConvoyUnit>& units,
        const PlayerSnapshot& player,
        double now_s);

    void refresh_follow_on_foot(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        const std::vector<ConvoyUnit>& units,
        double now_s);

    void refresh_combat(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        const EntityRef& threat,
        bool in_vehicle,
        double now_s);

    void tick_holding_post(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        const EntityRef& active_threat,
        double now_s,
        const TransitionFn& transition);

    void tick_combat_in_vehicle(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        const EntityRef& active_threat,
        double now_s,
        const TransitionFn& transition);

    void tick_combat_on_foot(
        ConvoyUnit& u,
        const PlayerSnapshot& player,
        const EntityRef& active_threat,
        double now_s,
        const TransitionFn& transition);

    void order_stay_follow_toggle(std::vector<ConvoyUnit>& units);
    void order_holster_toggle(std::vector<ConvoyUnit>& units);
    void set_weapons_holstered(std::vector<ConvoyUnit>& units, bool holstered);
    void order_post_at_player(std::vector<ConvoyUnit>& units);
    void order_takedown_aimed(std::vector<ConvoyUnit>& units);

private:
    INativeAdapter& adapter_;
    Diagnostics& diag_;
    ConvoyConfig& config_;
    DrivingCallRecorder& trace_;
    DrivingController& driving_;
    EntityRef marked_target_;
    EntityRef last_engaged_threat_;
    int last_wanted_level_ = -1;
};

} // namespace convoy
