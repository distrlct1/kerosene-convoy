// Offline selftest verifying math, config INI parsing, catalog caps,
// async spawn generation_id cancellation, and the 14-state convoy FSM.

#include "config_store.h"
#include "convoy_brain.h"
#include "convoy_math.h"
#include "convoy_types.h"
#include "diagnostics.h"
#include "native_adapter.h"
#include "spawn_manager.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

#define CHECK(cond, msg)                                                                   \
    do {                                                                                   \
        if (!(cond)) {                                                                     \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg));         \
            ++g_failures;                                                                  \
        }                                                                                  \
    } while (0)

bool near(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}

class MockAdapter final : public convoy::INativeAdapter {
public:
    convoy::PlayerSnapshot player;
    convoy::Phase1Constants consts;
    std::vector<convoy::EntityRef> threats;
    convoy::EntityRef aimed;
    convoy::EntityRef story_lead;
    std::map<uint64_t, convoy::EntityRef> entity_veh;
    std::map<uint64_t, convoy::Vec3> entity_pos;
    std::map<uint64_t, bool> exists;
    std::map<uint64_t, bool> dead;
    std::map<uint64_t, float> top_speed_mod;
    std::map<uint64_t, bool> indestructible;

    uint64_t next_ent = 100;
    uint64_t next_spawn_h = 1;
    struct Pending {
        int ticks_left = 1;
        convoy::EntityRef ent;
        bool fail = false;
    };
    std::map<uint64_t, Pending> pending;

    int deleted_count = 0;
    int escort_calls = 0;
    int follow_veh_calls = 0;
    int follow_ped_calls = 0;
    int reverse_nudges = 0;
    int warp_calls = 0;
    int combat_calls = 0;
    int driveby_calls = 0;
    int revert_calls = 0;
    int auto_repair_calls = 0;
    float last_follow_ped_speed = 0.0f;
    bool fail_next_spawns = false;

    convoy::PlayerSnapshot query_player() override { return player; }
    bool entity_exists(const convoy::EntityRef& e) override { return e.valid() && exists[e.a]; }
    bool entity_is_dead(const convoy::EntityRef& e) override { return !e.valid() || dead[e.a]; }
    convoy::Vec3 get_entity_coords(const convoy::EntityRef& e) override { return entity_pos[e.a]; }
    float get_entity_heading_rad(const convoy::EntityRef&) override { return 0.0f; }
    float get_entity_speed_mps(const convoy::EntityRef&) override { return 10.0f; }
    convoy::ModelKey get_entity_model(const convoy::EntityRef&) override { return 0x1122334455667788ull; }
    convoy::EntityRef get_vehicle_ped_is_in(const convoy::EntityRef& ped) override { return entity_veh[ped.a]; }
    convoy::EntityRef get_ped_in_seat(const convoy::EntityRef&, int) override { return {}; }
    bool is_vehicle_seat_free(const convoy::EntityRef&, int) override { return true; }
    bool is_vehicle_driveable(const convoy::EntityRef&) override { return true; }
    bool find_safe_ground_near(const convoy::Vec3& p, float, convoy::Vec3& out, float& h) override { out = p; h = 0.0f; return true; }
    bool get_aimed_entity(convoy::EntityRef& out) override { if (!aimed.valid()) return false; out = aimed; return true; }
    bool is_story_lead(const convoy::EntityRef& ped) override { return ped == story_lead || ped == player.ped; }
    bool is_protected_npc(const convoy::EntityRef&) override { return false; }
    std::vector<convoy::EntityRef> find_hostile_threats(const convoy::Vec3&, float) override { return threats; }

    uint64_t spawn_vehicle_begin(convoy::ModelKey, const convoy::Vec3& pos, float) override {
        const uint64_t h = next_spawn_h++;
        convoy::EntityRef e{next_ent++, 0xABCD};
        pending[h] = Pending{2, e, fail_next_spawns};
        entity_pos[e.a] = pos;
        return h;
    }
    uint64_t spawn_ped_begin(convoy::ModelKey, const convoy::Vec3& pos, float) override {
        const uint64_t h = next_spawn_h++;
        convoy::EntityRef e{next_ent++, 0xBEEF};
        pending[h] = Pending{2, e, fail_next_spawns};
        entity_pos[e.a] = pos;
        return h;
    }
    convoy::SpawnPollStatus spawn_poll(uint64_t handle, convoy::EntityRef& out) override {
        auto it = pending.find(handle);
        if (it == pending.end()) return convoy::SpawnPollStatus::Failed;
        if (it->second.fail) {
            pending.erase(it);
            return convoy::SpawnPollStatus::Failed;
        }
        if (it->second.ticks_left-- > 0) return convoy::SpawnPollStatus::Pending;
        out = it->second.ent;
        exists[out.a] = true;
        pending.erase(it);
        return convoy::SpawnPollStatus::Ready;
    }
    void spawn_cancel(uint64_t handle) override { pending.erase(handle); }
    void delete_entity(const convoy::EntityRef& e) override {
        ++deleted_count;
        exists[e.a] = false;
    }
    convoy::ModelKey resolve_model_key(const char*) override { return 0x6B13B6B43F959856ull; }

    void set_entity_coords_heading(const convoy::EntityRef& e, const convoy::Vec3& pos, float) override {
        ++warp_calls;
        entity_pos[e.a] = pos;
    }
    void set_entity_velocity_zero(const convoy::EntityRef&) override {}
    void set_vehicle_on_ground(const convoy::EntityRef&) override {}
    void task_enter_vehicle(const convoy::EntityRef& ped, const convoy::EntityRef& veh, int, float) override {
        entity_veh[ped.a] = veh;
    }
    void task_leave_vehicle(const convoy::EntityRef& ped, const convoy::EntityRef&) override {
        entity_veh[ped.a] = {};
    }
    void task_warp_into_vehicle(const convoy::EntityRef& ped, const convoy::EntityRef& veh, int) override {
        entity_veh[ped.a] = veh;
    }
    void task_vehicle_escort(const convoy::EntityRef&, const convoy::EntityRef&, const convoy::EntityRef&,
                             int, float, uint32_t, float) override { ++escort_calls; }
    void task_vehicle_follow(const convoy::EntityRef&, const convoy::EntityRef&, const convoy::EntityRef&,
                             float, uint32_t, int) override { ++follow_veh_calls; }
    void task_vehicle_drive_to_coord(const convoy::EntityRef&, const convoy::EntityRef&, const convoy::Vec3&,
                                     float, uint32_t, float) override {}
    void task_vehicle_chase(const convoy::EntityRef&, const convoy::EntityRef&) override {}
    void task_vehicle_reverse_nudge(const convoy::EntityRef&, const convoy::EntityRef&) override { ++reverse_nudges; }
    void task_follow_ped_offset(const convoy::EntityRef&, const convoy::EntityRef&, const convoy::Vec3&,
                                float move_speed, float) override {
        ++follow_ped_calls;
        last_follow_ped_speed = move_speed;
    }
    void task_guard_position(const convoy::EntityRef&, float, float) override {}
    void clear_ped_tasks(const convoy::EntityRef&) override {}

    void set_drive_cruise_speed(const convoy::EntityRef&, float) override {}
    void set_driver_ability(const convoy::EntityRef&, float) override {}
    void set_driver_aggressiveness(const convoy::EntityRef&, float) override {}
    void set_vehicle_limit_speed_inactive(const convoy::EntityRef&, bool) override {}
    void set_vehicle_lights(const convoy::EntityRef&, convoy::LightsMode) override {}
    void set_vehicle_siren(const convoy::EntityRef&, bool, bool) override {}
    void set_vehicle_tyres_can_burst(const convoy::EntityRef&, bool) override {}

    void setup_ally_relationships(const convoy::EntityRef&, bool) override {}
    void set_ped_combat_stats(const convoy::EntityRef&, float, float) override {}
    void give_and_select_weapon(const convoy::EntityRef&, convoy::ModelKey, bool) override {}
    void set_ped_holstered(const convoy::EntityRef&, bool) override {}
    void task_combat_ped(const convoy::EntityRef&, const convoy::EntityRef&) override { ++combat_calls; }
    void task_driveby_target(const convoy::EntityRef&, const convoy::EntityRef&) override { ++driveby_calls; }

    float get_entity_health_ratio(const convoy::EntityRef&) override { return 1.0f; }
    void set_ped_godmode(const convoy::EntityRef&, bool) override {}
    void set_ped_health_mult(const convoy::EntityRef&, float) override {}
    void set_ped_no_knockoff(const convoy::EntityRef&, bool) override {}
    void set_vehicle_indestructible(const convoy::EntityRef& veh, bool on) override { indestructible[veh.a] = on; }
    void auto_repair_if_damaged(const convoy::EntityRef&) override { ++auto_repair_calls; }
    void set_vehicle_top_speed_modifier(const convoy::EntityRef& veh, float m) override { top_speed_mod[veh.a] = m; }
    void revert_all_hygiene() override {
        ++revert_calls;
        for (auto& kv : top_speed_mod) kv.second = 1.0f;
        for (auto& kv : indestructible) kv.second = false;
    }

    int add_entity_blip(const convoy::EntityRef&, uint32_t) override { return 1; }
    void remove_blip(int) override {}
    void play_radio_cue(const convoy::Vec3&, float) override {}
    convoy::Phase1Constants& constants() noexcept override { return consts; }
};

void test_math() {
    using namespace convoy;
    CHECK(sizeof(EntityRef) == 16, "EntityRef must be 16 bytes");
    CHECK(near(normalize_rad(kTwoPi + 0.5f), 0.5f), "normalize_rad wraps > pi");
    CHECK(near(normalize_rad(-kTwoPi - 0.5f), -0.5f), "normalize_rad wraps < -pi");

    // Facing 0 rad -> ahead is (0, +1), right is (+1, 0)
    const Vec3 fwd0 = rotate_local_to_world_rad(Vec3{0.0f, 10.0f, 0.0f}, 0.0f);
    CHECK(near(fwd0.x, 0.0f) && near(fwd0.y, 10.0f), "heading 0 forward");

    // Facing +pi/2 rad -> ahead is (-1, 0)
    const Vec3 fwd90 = rotate_local_to_world_rad(Vec3{0.0f, 10.0f, 0.0f}, kPi * 0.5f);
    CHECK(near(fwd90.x, -10.0f) && near(fwd90.y, 0.0f), "heading +pi/2 forward");

    // Narrow collapse at low speed collapses DiamondBox flank to column (x == 0)
    const Vec3 collapsed = compute_formation_offset_rad(
        FormationPreset::DiamondBox, 2, 4, 10.0f, 0.0f, true, 1.0f, false);
    CHECK(near(collapsed.x, 0.0f), "narrow collapse centers lateral offset");

    // Speed match ramps up when lagging behind
    const float s_band = compute_speed_match_mps(20.0f, 4.0f, 25.0f, 55.0f, true);
    const float s_lag  = compute_speed_match_mps(20.0f, 40.0f, 25.0f, 55.0f, true);
    CHECK(near(s_band, 20.0f), "speed match holds leader speed in band");
    CHECK(s_lag > s_band && s_lag <= 55.0f, "speed match boosts when lagging");
}

void test_config_store() {
    using namespace convoy;
    NamedPreset p;
    p.id = "executive_escort";
    p.config.formation_preset = FormationPreset::DiamondBox;
    p.config.drive_style_raw_int = 12345;
    p.config.escort_vehicle_count = 2;
    p.config.slots[0].vehicle_key = 0xDEADBEEFCAFEBABEull;
    p.config.slots[0].plate_text = "CONVOY1";

    const std::string ini = serialize_presets_ini({p});
    std::vector<NamedPreset> parsed;
    CHECK(parse_presets_ini(ini, parsed), "parse_presets_ini succeeds");
    CHECK(parsed.size() == 1, "one preset parsed");
    if (!parsed.empty()) {
        CHECK(parsed[0].id == "executive_escort", "preset id matches");
        CHECK(parsed[0].config.formation_preset == FormationPreset::DiamondBox, "formation round-trips");
        CHECK(parsed[0].config.drive_style_raw_int == 12345, "raw style round-trips");
        CHECK(parsed[0].config.slots[0].vehicle_key == 0xDEADBEEFCAFEBABEull, "64-bit hex key round-trips");
        CHECK(parsed[0].config.slots[0].plate_text == "CONVOY1", "plate text round-trips");
    }

    // Guard posts round-trip in radians
    GuardPostConfig gp;
    gp.name = "safehouse_gate";
    gp.model_key = 0x6B13B6B43F959856ull;
    gp.position = Vec3{10.5f, -20.25f, 30.0f};
    gp.heading_rad = 1.57f;
    gp.radius_m = 12.0f;
    std::vector<GuardPostConfig> parsed_posts;
    CHECK(parse_posts_ini(serialize_posts_ini({gp}), parsed_posts), "parse_posts_ini succeeds");
    CHECK(parsed_posts.size() == 1 && near(parsed_posts[0].heading_rad, 1.57f), "post heading_rad round-trips");

    // Custom catalog enforces 2,000-entry cap per category
    std::string big_cat;
    for (int i = 0; i < 2050; ++i) {
        big_cat += "Escorts|veh_" + std::to_string(i) + "|0x1234\n";
    }
    std::vector<CustomCatalogEntry> entries;
    parse_custom_catalog_txt(big_cat, entries);
    CHECK(entries.size() == kMaxCustomEntries, "custom catalog capped at 2000 per category");

    // Atomic file write + read back
    const std::string tmp_path = "selftest_atomic.tmpcheck";
    CHECK(write_file_atomic(tmp_path, ini), "atomic write succeeds");
    std::string read_back;
    CHECK(read_file_text(tmp_path, read_back) && read_back == ini, "atomic write content matches");
    std::remove(tmp_path.c_str());
}

void test_spawn_cancellation() {
    MockAdapter adapter;
    convoy::SpawnManager sm(2, 12.0);
    sm.enqueue(0, -1, convoy::SpawnKind::Vehicle, 0x111, {0, 0, 0}, 0.0f, 0.0);

    // Dispatch on tick 1
    int callbacks = 0;
    sm.tick(adapter, 0.1, [&](const convoy::SpawnResult&) { ++callbacks; });
    CHECK(sm.pending_count() == 1, "spawn still pending after dispatch");

    // Cancel before status Ready arrives
    sm.bump_generation_and_cancel_all();

    // Advance until backend completes: canceled late-arriving entity must be deleted!
    for (int t = 0; t < 4; ++t) {
        sm.tick(adapter, 0.2 + t * 0.1, [&](const convoy::SpawnResult& r) {
            CHECK(r.canceled && !r.succeeded, "canceled spawn reports canceled");
            ++callbacks;
        });
    }
    CHECK(callbacks == 1, "completion callback fired once");
    CHECK(adapter.deleted_count == 1, "late-arriving entity immediately deleted");
    CHECK(sm.canceled_cleanup_count() == 1, "cleanup counter incremented");
}

void test_fsm_lifecycle_and_hygiene() {
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0, 0, 0};
    adapter.player.speed_mps = 15.0f;
    adapter.story_lead = {999, 0};

    convoy::Diagnostics diag(32, 0.0);
    convoy::ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].enabled = true;
    cfg.slots[0].crew_count = 2;
    cfg.veh_indestructible = true;
    cfg.veh_top_speed_mod = 1.6f;
    cfg.ped_sprint_dist_m = 8.0f;
    cfg.stuck_timeout_s = 2.0f;
    cfg.warp_enabled = true;
    cfg.warp_distance_m = 200.0f;

    convoy::ConvoyBrain brain(adapter, diag, cfg);
    double now = 0.0;
    brain.deploy_all(now);
    CHECK(brain.unit(0).state == convoy::UnitState::Spawning, "deploy enters Spawning");

    // Advance until spawned & boarded & escorting
    for (int i = 0; i < 20; ++i) {
        now += 0.25;
        brain.tick(0.25, now);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::Escorting, "reaches Escorting");
    CHECK(adapter.escort_calls > 0, "issued TASK_VEHICLE_ESCORT");
    const uint64_t veh_id = brain.unit(0).vehicle.a;
    CHECK(adapter.indestructible[veh_id], "indestructible applied");
    CHECK(near(adapter.top_speed_mod[veh_id], 1.6f), "top_speed_modifier applied");

    // Player exits vehicle -> FollowingOnFoot & >8 m sprint
    adapter.player.in_vehicle = false;
    adapter.player.position = {20.0f, 0.0f, 0.0f};
    for (int i = 0; i < 5; ++i) {
        now += 0.25;
        brain.tick(0.25, now);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::FollowingOnFoot, "exits to FollowingOnFoot");
    CHECK(adapter.follow_ped_calls > 0 && adapter.last_follow_ped_speed >= 3.0f, "sprints when > 8 m away");

    // Story lead protection: aiming at Jason/Lucia must NOT trigger combat
    adapter.aimed = adapter.story_lead;
    brain.order_takedown_aimed();
    CHECK(adapter.combat_calls == 0, "story lead protected from takedown order");

    // Hostile threat triggers combat
    convoy::EntityRef hostile{555, 0};
    adapter.exists[555] = true;
    adapter.threats = {hostile};
    for (int i = 0; i < 4; ++i) {
        now += 0.25;
        brain.tick(0.25, now);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::CombatOnFoot, "enters CombatOnFoot on threat");
    CHECK(adapter.combat_calls >= 2, "all guards engage threat");
    adapter.threats.clear();

    // Stuck recovery & warp back in vehicle
    adapter.player.in_vehicle = true;
    adapter.player.speed_mps = 15.0f;
    for (int i = 0; i < 14; ++i) {
        now += 0.5;
        brain.tick(0.5, now);
    }
    CHECK(adapter.reverse_nudges > 0, "stuck recovery triggered reverse nudge");

    // Emergency regroup -> CatchupWarp -> Escorting
    brain.emergency_regroup(now);
    now += 0.25;
    brain.tick(0.25, now);
    CHECK(adapter.warp_calls > 0, "emergency regroup warped unit");

    // Dismiss cleanly reverts all hygiene flags
    brain.dismiss_all(now);
    CHECK(brain.unit(0).state == convoy::UnitState::Unspawned, "dismiss returns to Unspawned");
    CHECK(adapter.revert_calls > 0, "dismiss reverted all hygiene");
    CHECK(!adapter.indestructible[veh_id], "indestructible reverted");
    CHECK(near(adapter.top_speed_mod[veh_id], 1.0f), "top_speed_modifier reverted to 1.0");
}

void test_fault_isolation() {
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.fail_next_spawns = true;

    convoy::Diagnostics diag(16, 0.0);
    convoy::ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].enabled = true;
    cfg.slots[0].crew_count = 6; // Enough failures to hit fault threshold

    convoy::ConvoyBrain brain(adapter, diag, cfg);
    brain.deploy_all(0.0);
    for (int i = 0; i < 15; ++i) {
        brain.tick(0.1, i * 0.1);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::Faulted, "repeated spawn failures isolate slot into Faulted");
}

} // namespace

int main() {
    test_math();
    test_config_store();
    test_spawn_cancellation();
    test_fsm_lifecycle_and_hygiene();
    test_fault_isolation();

    if (g_failures == 0) {
        std::printf("[PASS] All Convoy & Escort offline selftests passed.\n");
        return 0;
    }
    std::fprintf(stderr, "[FAIL] %d selftest assertion(s) failed.\n", g_failures);
    return 1;
}
