#pragma once

#include "eod/math_types.hpp"
#include "eod/net_packets.hpp"

#include <cstdint>
#include <vector>

namespace eod::server {

enum class BotArchetype : std::uint8_t {
    TacticalRifle = 0,
    MeleeZombie = 1,
};

enum class BotFsmState : std::uint8_t {
    PatrolObjective = 0,
    AlertInvestigate = 1,
    Combat = 2,
    SeekCover = 3,
    MeleeSwarm = 4,
    Dead = 5,
};

enum class SoundStimulusType : std::uint8_t {
    FootstepCrouch = 0,
    FootstepWalk = 1,
    FootstepSprint = 2,
    GunshotSuppressed = 3,
    GunshotLoud = 4,
};

struct SoundStimulus {
    Vec3 origin{};
    SoundStimulusType type{SoundStimulusType::GunshotLoud};
    std::uint32_t source_entity_id{0u};
};

struct CoverCandidate {
    Vec3 position{};
    Vec3 cover_normal{0.0f, 0.0f, 1.0f};
    bool blocks_threat_los{false};
    bool occupied{false};
};

struct BotPerceptionInput {
    bool has_target_los{false};
    std::uint32_t target_entity_id{0u};
    Vec3 target_position{};
    bool has_sound{false};
    SoundStimulus loudest_sound{};
    bool took_damage_this_tick{false};
    Vec3 damage_origin{};
    std::vector<CoverCandidate> cover_candidates{};
    std::vector<Vec3> nearby_bot_positions{};
};

struct BotConfig {
    // Vision
    float vision_range_m{45.0f};
    float vision_half_fov_rad{1.05f}; // ~60 degrees

    // Dynamic hearing base radii
    float crouch_hear_m{2.0f};
    float walk_hear_m{6.5f};
    float sprint_hear_m{14.0f};
    float suppressed_shot_hear_m{16.0f};
    float loud_shot_hear_m{42.0f};
    float alert_hearing_multiplier{1.25f};

    // Movement speeds (m/s)
    float patrol_speed{2.8f};
    float alert_speed{4.0f};
    float combat_speed{4.8f};
    float cover_sprint_speed{5.8f};
    float melee_chase_speed{6.2f};

    // Burst fire & dispersion
    std::uint32_t burst_min_shots{3u};
    std::uint32_t burst_max_shots{5u};
    float shot_interval_sec{0.11f};
    float burst_pause_sec{0.65f};
    float base_dispersion_rad{0.035f};
    float moving_dispersion_bonus_rad{0.025f};

    // Cover evaluation
    float cover_hp_threshold_ratio{0.45f};
    float cover_min_threat_dist_m{5.0f};
    float cover_max_search_dist_m{22.0f};
    float cover_hold_duration_sec{3.0f};
    float cover_arrival_dist_m{0.75f};

    // Melee / Zombie swarm anti-stacking
    float melee_range_m{1.85f};
    float melee_damage{22.0f};
    float melee_cooldown_sec{1.10f};
    float swarm_ring_radius_m{2.1f};
    float separation_radius_m{1.25f};
    float separation_weight{1.8f};

    // State timers & arrival tolerances
    float patrol_arrival_dist_m{1.2f};
    float investigate_arrival_dist_m{1.5f};
    float investigate_timeout_sec{5.0f};
    float los_memory_sec{3.5f};
    float eye_height_m{1.55f};
    float target_chest_height_m{1.25f};
};

struct BotActionOutput {
    Vec3 move_target{};
    float desired_speed{0.0f};
    float desired_yaw{0.0f};
    PlayerStance desired_stance{PlayerStance::Standing};
    bool fire_shot{false};
    Vec3 fire_direction{0.0f, 0.0f, -1.0f};
    std::uint32_t spread_seed{0u};
    bool perform_melee_attack{false};
    std::uint32_t melee_target_id{0u};
    float melee_damage{0.0f};
    SyntheticEntityState synthetic_state{};
};

float compute_dynamic_hearing_radius(SoundStimulusType type, BotFsmState state, const BotConfig& cfg) noexcept;

int evaluate_best_cover(
    const Vec3& bot_pos,
    const Vec3& threat_pos,
    const std::vector<CoverCandidate>& candidates,
    const BotConfig& cfg
) noexcept;

Vec3 compute_swarm_chase_target(
    std::uint32_t bot_slot_index,
    const Vec3& bot_pos,
    const Vec3& target_pos,
    const std::vector<Vec3>& nearby_bot_positions,
    const BotConfig& cfg
) noexcept;

Vec3 compute_bot_burst_direction(
    const Vec3& muzzle_pos,
    const Vec3& target_chest_pos,
    bool is_moving,
    std::uint32_t seed,
    const BotConfig& cfg
) noexcept;

// Server-authoritative modular FSM driving tactical rifle bots and melee/zombie swarm bots.
class TacticalBotFsm {
public:
    TacticalBotFsm(
        std::uint32_t entity_id,
        BotArchetype archetype,
        float max_hp = 100.0f,
        BotConfig config = {}
    );

    void set_patrol_waypoints(std::vector<Vec3> waypoints);
    void set_swarm_slot(std::uint32_t slot_index) noexcept { swarm_slot_index_ = slot_index; }

    BotActionOutput step(
        float dt,
        std::uint32_t tick,
        const Vec3& current_pos,
        float current_yaw,
        const BotPerceptionInput& perception
    );

    void apply_damage(float hp_damage) noexcept;

    bool is_alive() const noexcept { return state_ != BotFsmState::Dead && hp_ > 0.0f; }
    std::uint32_t entity_id() const noexcept { return entity_id_; }
    BotArchetype archetype() const noexcept { return archetype_; }
    BotFsmState state() const noexcept { return state_; }
    float hp() const noexcept { return hp_; }
    float max_hp() const noexcept { return max_hp_; }
    EntityKind entity_kind() const noexcept;
    SyntheticEntityState to_synthetic_state(const Vec3& current_pos, float current_yaw) const noexcept;

private:
    void step_patrol(float dt, const Vec3& current_pos, const BotPerceptionInput& perception, BotActionOutput& out);
    void step_alert(float dt, const Vec3& current_pos, float current_yaw, const BotPerceptionInput& perception, BotActionOutput& out);
    void step_combat(float dt, std::uint32_t tick, const Vec3& current_pos, const BotPerceptionInput& perception, BotActionOutput& out);
    void step_seek_cover(float dt, const Vec3& current_pos, const BotPerceptionInput& perception, BotActionOutput& out);
    void step_melee_swarm(float dt, const Vec3& current_pos, const BotPerceptionInput& perception, BotActionOutput& out);

    bool hears_stimulus(const Vec3& current_pos, const SoundStimulus& sound) const noexcept;
    void transition_to(BotFsmState next_state) noexcept;
    static float yaw_toward(const Vec3& from, const Vec3& to) noexcept;

    std::uint32_t entity_id_{0u};
    BotArchetype archetype_{BotArchetype::TacticalRifle};
    BotConfig config_{};
    BotFsmState state_{BotFsmState::PatrolObjective};

    float hp_{100.0f};
    float max_hp_{100.0f};
    EntityAnimState anim_state_{EntityAnimState::Idle};
    PlayerStance stance_{PlayerStance::Standing};
    bool is_firing_flag_{false};
    bool in_cover_flag_{false};

    std::vector<Vec3> patrol_waypoints_{};
    std::size_t patrol_index_{0u};

    Vec3 investigate_pos_{};
    float investigate_timer_{0.0f};
    float scan_phase_{0.0f};

    std::uint32_t target_entity_id_{0u};
    Vec3 last_known_target_pos_{};
    float los_lost_timer_{0.0f};

    // Burst fire state
    std::uint32_t burst_shots_remaining_{0u};
    float shot_cooldown_timer_{0.0f};
    float burst_pause_timer_{0.0f};
    std::uint32_t fire_counter_{0u};

    // Cover state
    Vec3 cover_target_pos_{};
    float cover_hold_timer_{0.0f};

    // Melee state
    std::uint32_t swarm_slot_index_{0u};
    float melee_cooldown_timer_{0.0f};
    float melee_anim_timer_{0.0f};
};

} // namespace eod::server
