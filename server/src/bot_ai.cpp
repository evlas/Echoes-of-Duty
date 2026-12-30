#include "bot_ai.hpp"

#include "eod/deterministic_sim.hpp"
#include "eod/simulation_constants.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace eod::server {

namespace {

constexpr float kGoldenAngleRad = 2.39996323f;

inline float horizontal_distance(const Vec3& a, const Vec3& b) noexcept {
    const float dx = b.x - a.x;
    const float dz = b.z - a.z;
    return std::sqrt(dx * dx + dz * dz);
}

inline std::uint32_t mix_seed(std::uint32_t a, std::uint32_t b, std::uint32_t c) noexcept {
    std::uint32_t x = a ^ (b * 0x9E3779B9u) ^ (c * 0x85EBCA6Bu);
    x ^= x >> 16u;
    x *= 0x7FEB352Du;
    x ^= x >> 15u;
    x *= 0x846CA68Bu;
    x ^= x >> 16u;
    return x;
}

} // namespace

float compute_dynamic_hearing_radius(SoundStimulusType type, BotFsmState state, const BotConfig& cfg) noexcept {
    float base = 0.0f;
    switch (type) {
        case SoundStimulusType::FootstepCrouch:
            base = cfg.crouch_hear_m;
            break;
        case SoundStimulusType::FootstepWalk:
            base = cfg.walk_hear_m;
            break;
        case SoundStimulusType::FootstepSprint:
            base = cfg.sprint_hear_m;
            break;
        case SoundStimulusType::GunshotSuppressed:
            base = cfg.suppressed_shot_hear_m;
            break;
        case SoundStimulusType::GunshotLoud:
            base = cfg.loud_shot_hear_m;
            break;
    }

    if (state == BotFsmState::AlertInvestigate ||
        state == BotFsmState::Combat ||
        state == BotFsmState::SeekCover) {
        return base * cfg.alert_hearing_multiplier;
    }
    return base;
}

int evaluate_best_cover(
    const Vec3& bot_pos,
    const Vec3& threat_pos,
    const std::vector<CoverCandidate>& candidates,
    const BotConfig& cfg
) noexcept {
    int best_index = -1;
    float best_score = std::numeric_limits<float>::infinity();

    for (std::size_t i = 0u; i < candidates.size(); ++i) {
        const CoverCandidate& c = candidates[i];
        if (!c.blocks_threat_los) {
            continue;
        }
        const float dist_to_bot = horizontal_distance(bot_pos, c.position);
        if (dist_to_bot > cfg.cover_max_search_dist_m) {
            continue;
        }
        const float dist_to_threat = horizontal_distance(threat_pos, c.position);

        // Lower score is better: prioritize closeness to bot, penalize occupied & too-close spots.
        float score = dist_to_bot;
        if (c.occupied) {
            score += 18.0f;
        }
        if (dist_to_threat < cfg.cover_min_threat_dist_m) {
            score += (cfg.cover_min_threat_dist_m - dist_to_threat) * 6.0f + 12.0f;
        }
        // Slight preference for mid-range engagement cover (~10..18m from threat).
        const float ideal_threat_dist = 12.0f;
        score += std::fabs(dist_to_threat - ideal_threat_dist) * 0.25f;

        if (score < best_score) {
            best_score = score;
            best_index = static_cast<int>(i);
        }
    }

    return best_index;
}

Vec3 compute_swarm_chase_target(
    std::uint32_t bot_slot_index,
    const Vec3& bot_pos,
    const Vec3& target_pos,
    const std::vector<Vec3>& nearby_bot_positions,
    const BotConfig& cfg
) noexcept {
    const float dist_to_target = horizontal_distance(bot_pos, target_pos);
    const float close_blend_start = cfg.melee_range_m * 1.4f;
    // Shrink ring offset gracefully as the bot closes into melee strike distance.
    const float ring_scale = std::clamp((dist_to_target - cfg.melee_range_m * 0.7f) /
                                            std::max(0.5f, close_blend_start),
                                        0.0f, 1.0f);

    const float angle = static_cast<float>(bot_slot_index) * kGoldenAngleRad;
    Vec3 goal{
        target_pos.x + std::cos(angle) * cfg.swarm_ring_radius_m * ring_scale,
        target_pos.y,
        target_pos.z + std::sin(angle) * cfg.swarm_ring_radius_m * ring_scale,
    };

    // Smooth inverse-distance boid separation prevents zombies from stacking on top of each other.
    Vec3 separation{0.0f, 0.0f, 0.0f};
    const float sep_rad = std::max(0.1f, cfg.separation_radius_m);
    for (const Vec3& other : nearby_bot_positions) {
        const float dx = bot_pos.x - other.x;
        const float dz = bot_pos.z - other.z;
        const float d = std::sqrt(dx * dx + dz * dz);
        if (d > 1e-4f && d < sep_rad) {
            const float push = (sep_rad - d) / sep_rad;
            separation.x += (dx / d) * push;
            separation.z += (dz / d) * push;
        }
    }

    goal.x += separation.x * cfg.separation_weight;
    goal.z += separation.z * cfg.separation_weight;
    return goal;
}

Vec3 compute_bot_burst_direction(
    const Vec3& muzzle_pos,
    const Vec3& target_chest_pos,
    bool is_moving,
    std::uint32_t seed,
    const BotConfig& cfg
) noexcept {
    const Vec3 aim_dir = (target_chest_pos - muzzle_pos).normalized_or_zero();
    if (aim_dir.length_sq() < 1e-6f) {
        return {0.0f, 0.0f, -1.0f};
    }
    const float spread = cfg.base_dispersion_rad + (is_moving ? cfg.moving_dispersion_bonus_rad : 0.0f);
    return compute_deterministic_spread_direction(aim_dir, spread, seed);
}

TacticalBotFsm::TacticalBotFsm(
    std::uint32_t entity_id,
    BotArchetype archetype,
    float max_hp,
    BotConfig config
)
    : entity_id_(entity_id),
      archetype_(archetype),
      config_(config),
      hp_(std::max(1.0f, max_hp)),
      max_hp_(std::max(1.0f, max_hp)),
      swarm_slot_index_(entity_id) {}

void TacticalBotFsm::set_patrol_waypoints(std::vector<Vec3> waypoints) {
    patrol_waypoints_ = std::move(waypoints);
    patrol_index_ = 0u;
}

void TacticalBotFsm::apply_damage(float hp_damage) noexcept {
    if (state_ == BotFsmState::Dead || hp_damage <= 0.0f) {
        return;
    }
    hp_ = std::max(0.0f, hp_ - hp_damage);
    if (hp_ <= 0.0f) {
        transition_to(BotFsmState::Dead);
    }
}

EntityKind TacticalBotFsm::entity_kind() const noexcept {
    return (archetype_ == BotArchetype::MeleeZombie)
               ? EntityKind::MeleeZombieBot
               : EntityKind::TacticalBot;
}

SyntheticEntityState TacticalBotFsm::to_synthetic_state(const Vec3& current_pos, float current_yaw) const noexcept {
    SyntheticEntityState s{};
    s.entity_id = entity_id_;
    s.position = current_pos;
    s.yaw = current_yaw;
    s.anim_state = anim_state_;
    s.stance = stance_;
    s.entity_kind = entity_kind();
    s.flags = SyntheticEntityFlag::kNone;
    if (is_alive()) {
        s.flags |= SyntheticEntityFlag::kAlive;
    }
    if (is_firing_flag_) {
        s.flags |= SyntheticEntityFlag::kFiring;
    }
    if (in_cover_flag_) {
        s.flags |= SyntheticEntityFlag::kInCover;
    }
    return s;
}

BotActionOutput TacticalBotFsm::step(
    float dt,
    std::uint32_t tick,
    const Vec3& current_pos,
    float current_yaw,
    const BotPerceptionInput& perception
) {
    BotActionOutput out{};
    out.move_target = current_pos;
    out.desired_yaw = current_yaw;
    out.desired_stance = stance_;
    is_firing_flag_ = false;
    in_cover_flag_ = false;

    const float safe_dt = std::max(0.0f, dt);
    melee_cooldown_timer_ = std::max(0.0f, melee_cooldown_timer_ - safe_dt);
    melee_anim_timer_ = std::max(0.0f, melee_anim_timer_ - safe_dt);
    shot_cooldown_timer_ = std::max(0.0f, shot_cooldown_timer_ - safe_dt);
    burst_pause_timer_ = std::max(0.0f, burst_pause_timer_ - safe_dt);

    if (!is_alive()) {
        state_ = BotFsmState::Dead;
        anim_state_ = EntityAnimState::Dead;
        out.desired_speed = 0.0f;
        out.synthetic_state = to_synthetic_state(current_pos, current_yaw);
        return out;
    }

    switch (state_) {
        case BotFsmState::PatrolObjective:
            step_patrol(safe_dt, current_pos, perception, out);
            break;
        case BotFsmState::AlertInvestigate:
            step_alert(safe_dt, current_pos, current_yaw, perception, out);
            break;
        case BotFsmState::Combat:
            step_combat(safe_dt, tick, current_pos, perception, out);
            break;
        case BotFsmState::SeekCover:
            step_seek_cover(safe_dt, current_pos, perception, out);
            break;
        case BotFsmState::MeleeSwarm:
            step_melee_swarm(safe_dt, current_pos, perception, out);
            break;
        case BotFsmState::Dead:
            anim_state_ = EntityAnimState::Dead;
            break;
    }

    out.desired_stance = stance_;
    out.synthetic_state = to_synthetic_state(current_pos, out.desired_yaw);
    return out;
}

void TacticalBotFsm::step_patrol(
    float,
    const Vec3& current_pos,
    const BotPerceptionInput& perception,
    BotActionOutput& out
) {
    stance_ = PlayerStance::Standing;

    if (perception.has_target_los) {
        target_entity_id_ = perception.target_entity_id;
        last_known_target_pos_ = perception.target_position;
        los_lost_timer_ = 0.0f;
        transition_to(archetype_ == BotArchetype::MeleeZombie ? BotFsmState::MeleeSwarm : BotFsmState::Combat);
        out.desired_yaw = yaw_toward(current_pos, last_known_target_pos_);
        anim_state_ = (archetype_ == BotArchetype::MeleeZombie) ? EntityAnimState::MeleeCharge : EntityAnimState::CombatRun;
        return;
    }

    if (perception.took_damage_this_tick) {
        investigate_pos_ = perception.damage_origin;
        investigate_timer_ = config_.investigate_timeout_sec;
        transition_to(BotFsmState::AlertInvestigate);
        out.move_target = investigate_pos_;
        out.desired_speed = config_.alert_speed;
        out.desired_yaw = yaw_toward(current_pos, investigate_pos_);
        anim_state_ = EntityAnimState::AlertMove;
        return;
    }

    if (perception.has_sound && hears_stimulus(current_pos, perception.loudest_sound)) {
        investigate_pos_ = perception.loudest_sound.origin;
        investigate_timer_ = config_.investigate_timeout_sec;
        transition_to(BotFsmState::AlertInvestigate);
        out.move_target = investigate_pos_;
        out.desired_speed = config_.alert_speed;
        out.desired_yaw = yaw_toward(current_pos, investigate_pos_);
        anim_state_ = EntityAnimState::AlertMove;
        return;
    }

    if (patrol_waypoints_.empty()) {
        out.desired_speed = 0.0f;
        anim_state_ = EntityAnimState::Idle;
        return;
    }

    Vec3 wp = patrol_waypoints_[patrol_index_ % patrol_waypoints_.size()];
    if (horizontal_distance(current_pos, wp) <= config_.patrol_arrival_dist_m) {
        patrol_index_ = (patrol_index_ + 1u) % patrol_waypoints_.size();
        wp = patrol_waypoints_[patrol_index_];
    }

    out.move_target = wp;
    out.desired_speed = config_.patrol_speed;
    out.desired_yaw = yaw_toward(current_pos, wp);
    anim_state_ = EntityAnimState::PatrolWalk;
}

void TacticalBotFsm::step_alert(
    float dt,
    const Vec3& current_pos,
    float current_yaw,
    const BotPerceptionInput& perception,
    BotActionOutput& out
) {
    stance_ = PlayerStance::Standing;

    if (perception.has_target_los) {
        target_entity_id_ = perception.target_entity_id;
        last_known_target_pos_ = perception.target_position;
        los_lost_timer_ = 0.0f;
        transition_to(archetype_ == BotArchetype::MeleeZombie ? BotFsmState::MeleeSwarm : BotFsmState::Combat);
        out.desired_yaw = yaw_toward(current_pos, last_known_target_pos_);
        anim_state_ = (archetype_ == BotArchetype::MeleeZombie) ? EntityAnimState::MeleeCharge : EntityAnimState::CombatRun;
        return;
    }

    if (perception.took_damage_this_tick) {
        investigate_pos_ = perception.damage_origin;
        investigate_timer_ = config_.investigate_timeout_sec;
    } else if (perception.has_sound && hears_stimulus(current_pos, perception.loudest_sound)) {
        investigate_pos_ = perception.loudest_sound.origin;
        investigate_timer_ = config_.investigate_timeout_sec;
    }

    investigate_timer_ -= dt;
    if (investigate_timer_ <= 0.0f) {
        transition_to(BotFsmState::PatrolObjective);
        anim_state_ = EntityAnimState::PatrolWalk;
        return;
    }

    const float dist = horizontal_distance(current_pos, investigate_pos_);
    if (dist > config_.investigate_arrival_dist_m) {
        out.move_target = investigate_pos_;
        out.desired_speed = config_.alert_speed;
        out.desired_yaw = yaw_toward(current_pos, investigate_pos_);
        anim_state_ = EntityAnimState::AlertMove;
    } else {
        scan_phase_ += dt * 1.8f;
        out.move_target = current_pos;
        out.desired_speed = 0.0f;
        out.desired_yaw = current_yaw + std::sin(scan_phase_) * 0.04f;
        anim_state_ = EntityAnimState::Idle;
    }
}

void TacticalBotFsm::step_combat(
    float dt,
    std::uint32_t tick,
    const Vec3& current_pos,
    const BotPerceptionInput& perception,
    BotActionOutput& out
) {
    stance_ = PlayerStance::Standing;

    if (perception.has_target_los) {
        target_entity_id_ = perception.target_entity_id;
        last_known_target_pos_ = perception.target_position;
        los_lost_timer_ = 0.0f;
    } else {
        los_lost_timer_ += dt;
        if (los_lost_timer_ >= config_.los_memory_sec) {
            investigate_pos_ = last_known_target_pos_;
            investigate_timer_ = config_.investigate_timeout_sec;
            transition_to(BotFsmState::AlertInvestigate);
            anim_state_ = EntityAnimState::AlertMove;
            return;
        }
    }

    // Low-HP cover evaluation (tactical rifle bots only).
    const float hp_ratio = hp_ / max_hp_;
    if (hp_ratio <= config_.cover_hp_threshold_ratio && !perception.cover_candidates.empty()) {
        const int best_idx = evaluate_best_cover(current_pos, last_known_target_pos_, perception.cover_candidates, config_);
        if (best_idx >= 0) {
            cover_target_pos_ = perception.cover_candidates[static_cast<std::size_t>(best_idx)].position;
            cover_hold_timer_ = config_.cover_hold_duration_sec;
            transition_to(BotFsmState::SeekCover);
            out.move_target = cover_target_pos_;
            out.desired_speed = config_.cover_sprint_speed;
            out.desired_yaw = yaw_toward(current_pos, cover_target_pos_);
            anim_state_ = EntityAnimState::CombatRun;
            return;
        }
    }

    out.desired_yaw = yaw_toward(current_pos, last_known_target_pos_);
    const float dist = horizontal_distance(current_pos, last_known_target_pos_);

    // Maintain tactical engagement band (10..20 m) while keeping LOS.
    bool is_moving = false;
    if (!perception.has_target_los || dist > 20.0f) {
        out.move_target = last_known_target_pos_;
        out.desired_speed = config_.combat_speed;
        is_moving = true;
    } else if (dist < 7.0f) {
        const Vec3 away = (current_pos - last_known_target_pos_).normalized_or_zero();
        out.move_target = current_pos + Vec3{away.x, 0.0f, away.z} * 4.0f;
        out.desired_speed = config_.patrol_speed;
        is_moving = true;
    } else {
        out.move_target = current_pos;
        out.desired_speed = 0.0f;
    }

    if (perception.has_target_los) {
        if (burst_shots_remaining_ == 0u && burst_pause_timer_ <= 0.0f) {
            const std::uint32_t span = (config_.burst_max_shots >= config_.burst_min_shots)
                                           ? (config_.burst_max_shots - config_.burst_min_shots + 1u)
                                           : 1u;
            burst_shots_remaining_ = config_.burst_min_shots + (mix_seed(entity_id_, tick, fire_counter_) % span);
        }

        if (burst_shots_remaining_ > 0u && shot_cooldown_timer_ <= 0.0f) {
            const Vec3 muzzle{current_pos.x, current_pos.y + config_.eye_height_m, current_pos.z};
            const Vec3 chest{
                last_known_target_pos_.x,
                last_known_target_pos_.y + config_.target_chest_height_m,
                last_known_target_pos_.z,
            };
            const std::uint32_t seed = mix_seed(entity_id_, tick, ++fire_counter_);
            out.fire_shot = true;
            out.fire_direction = compute_bot_burst_direction(muzzle, chest, is_moving, seed, config_);
            out.spread_seed = seed;
            is_firing_flag_ = true;

            --burst_shots_remaining_;
            shot_cooldown_timer_ = config_.shot_interval_sec;
            if (burst_shots_remaining_ == 0u) {
                burst_pause_timer_ = config_.burst_pause_sec;
            }
        }
    }

    if (is_firing_flag_) {
        anim_state_ = EntityAnimState::Firing;
    } else if (is_moving) {
        anim_state_ = EntityAnimState::CombatRun;
    } else {
        anim_state_ = EntityAnimState::Idle;
    }
}

void TacticalBotFsm::step_seek_cover(
    float dt,
    const Vec3& current_pos,
    const BotPerceptionInput& perception,
    BotActionOutput& out
) {
    if (perception.has_target_los) {
        last_known_target_pos_ = perception.target_position;
    }

    const float dist = horizontal_distance(current_pos, cover_target_pos_);
    if (dist > config_.cover_arrival_dist_m) {
        stance_ = PlayerStance::Standing;
        out.move_target = cover_target_pos_;
        out.desired_speed = config_.cover_sprint_speed;
        out.desired_yaw = yaw_toward(current_pos, cover_target_pos_);
        anim_state_ = EntityAnimState::CombatRun;
        return;
    }

    // Reached cover: crouch and hold briefly. Exit back to combat if flanked or timer expires.
    stance_ = PlayerStance::Crouching;
    in_cover_flag_ = true;
    out.move_target = current_pos;
    out.desired_speed = 0.0f;
    out.desired_yaw = yaw_toward(current_pos, last_known_target_pos_);
    anim_state_ = EntityAnimState::CrouchCover;

    cover_hold_timer_ -= dt;
    if (perception.has_target_los || cover_hold_timer_ <= 0.0f) {
        stance_ = PlayerStance::Standing;
        in_cover_flag_ = false;
        transition_to(BotFsmState::Combat);
    }
}

void TacticalBotFsm::step_melee_swarm(
    float,
    const Vec3& current_pos,
    const BotPerceptionInput& perception,
    BotActionOutput& out
) {
    stance_ = PlayerStance::Standing;

    if (perception.has_target_los || perception.took_damage_this_tick) {
        if (perception.has_target_los) {
            target_entity_id_ = perception.target_entity_id;
            last_known_target_pos_ = perception.target_position;
        } else {
            last_known_target_pos_ = perception.damage_origin;
        }
    }

    const float dist = horizontal_distance(current_pos, last_known_target_pos_);
    out.desired_yaw = yaw_toward(current_pos, last_known_target_pos_);

    if (dist <= config_.melee_range_m) {
        out.move_target = current_pos;
        out.desired_speed = 0.0f;
        if (melee_cooldown_timer_ <= 0.0f) {
            out.perform_melee_attack = true;
            out.melee_target_id = target_entity_id_;
            out.melee_damage = config_.melee_damage;
            melee_cooldown_timer_ = config_.melee_cooldown_sec;
            melee_anim_timer_ = 0.35f;
        }
        anim_state_ = (melee_anim_timer_ > 0.0f) ? EntityAnimState::MeleeAttack : EntityAnimState::MeleeCharge;
        return;
    }

    out.move_target = compute_swarm_chase_target(
        swarm_slot_index_,
        current_pos,
        last_known_target_pos_,
        perception.nearby_bot_positions,
        config_
    );
    out.desired_speed = config_.melee_chase_speed;
    anim_state_ = (melee_anim_timer_ > 0.0f) ? EntityAnimState::MeleeAttack : EntityAnimState::MeleeCharge;
}

bool TacticalBotFsm::hears_stimulus(const Vec3& current_pos, const SoundStimulus& sound) const noexcept {
    if (sound.source_entity_id == entity_id_) {
        return false;
    }
    const float radius = compute_dynamic_hearing_radius(sound.type, state_, config_);
    return horizontal_distance(current_pos, sound.origin) <= radius;
}

void TacticalBotFsm::transition_to(BotFsmState next_state) noexcept {
    state_ = next_state;
    if (next_state != BotFsmState::SeekCover) {
        in_cover_flag_ = false;
    }
    if (next_state == BotFsmState::Combat) {
        stance_ = PlayerStance::Standing;
    }
    if (next_state == BotFsmState::Dead) {
        anim_state_ = EntityAnimState::Dead;
        is_firing_flag_ = false;
        in_cover_flag_ = false;
    }
}

float TacticalBotFsm::yaw_toward(const Vec3& from, const Vec3& to) noexcept {
    const float dx = to.x - from.x;
    const float dz = to.z - from.z;
    if (dx * dx + dz * dz < 1e-6f) {
        return 0.0f;
    }
    // Godot forward is -Z: yaw = atan2(-dx, -dz).
    return std::atan2(-dx, -dz);
}

} // namespace eod::server
