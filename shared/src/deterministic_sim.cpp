#include "eod/deterministic_sim.hpp"

#include "eod/simulation_constants.hpp"

#include <cmath>
#include <limits>

namespace eod {

namespace {

inline float move_toward_f(float current, float target, float max_delta) noexcept {
    if (std::fabs(target - current) <= max_delta) {
        return target;
    }
    return current + ((target > current) ? max_delta : -max_delta);
}

inline Vec3 closest_point_on_segment(const Vec3& a, const Vec3& b, const Vec3& p, float& out_t) noexcept {
    const Vec3 ab = b - a;
    const float ab_len_sq = ab.length_sq();
    if (ab_len_sq <= 1e-12f) {
        out_t = 0.0f;
        return a;
    }
    const float t = clamp_f((p - a).dot(ab) / ab_len_sq, 0.0f, 1.0f);
    out_t = t;
    return a + ab * t;
}

inline Vec3 build_forward_horizontal(float yaw_rad) noexcept {
    // Godot convention: yaw=0 faces -Z; rotating (0, 0, -1) around +Y by yaw gives (-sin(yaw), 0, -cos(yaw)).
    return {-std::sin(yaw_rad), 0.0f, -std::cos(yaw_rad)};
}

inline Vec3 build_right_horizontal(float yaw_rad) noexcept {
    // Rotating (1, 0, 0) around +Y by yaw gives (cos(yaw), 0, -sin(yaw)).
    return {std::cos(yaw_rad), 0.0f, -std::sin(yaw_rad)};
}

} // namespace

float get_stance_eye_height(PlayerStance stance, const MovementProfileData& profile) noexcept {
    switch (stance) {
    case PlayerStance::Crouching:
        return profile.crouching_eye_height;
    case PlayerStance::Prone:
        return 0.35f;
    case PlayerStance::Standing:
    default:
        return profile.standing_eye_height;
    }
}

float compute_max_horizontal_speed(
    const InputFrame& input,
    PlayerStance stance,
    const MovementProfileData& profile
) noexcept {
    float speed = profile.walk_speed;
    if (stance == PlayerStance::Crouching) {
        speed = profile.crouch_speed;
    } else if (stance == PlayerStance::Prone) {
        speed = profile.crouch_speed * 0.45f;
    } else if (input.has_button(InputButton::kWalk)) {
        speed = profile.tactical_walk_speed;
    } else if (input.has_button(InputButton::kSprint) && input.move_axis.y > 0.1f &&
               !input.has_button(InputButton::kAds)) {
        speed = profile.sprint_speed;
    }

    if (input.has_button(InputButton::kAds)) {
        speed *= profile.ads_speed_multiplier;
    }
    return speed;
}

PlayerStateSnapshot simulate_movement_step(
    const PlayerStateSnapshot& current_state,
    const InputFrame& input,
    const MovementProfileData& profile,
    bool is_grounded,
    float floor_y
) noexcept {
    PlayerStateSnapshot next = current_state;
    next.tick = current_state.tick + 1u;

    if (!current_state.is_alive() || !input.is_finite_and_valid()) {
        next.velocity = {0.0f, 0.0f, 0.0f};
        return next;
    }

    const float dt = (input.delta > 0.0f) ? input.delta : kFixedDelta;

    // Resolve stance from input buttons.
    if (input.has_button(InputButton::kCrouch)) {
        next.stance = PlayerStance::Crouching;
    } else {
        next.stance = PlayerStance::Standing;
    }

    if (input.has_button(InputButton::kAds)) {
        next.flags |= PlayerStateFlag::kAds;
    } else {
        next.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kAds);
    }

    const Vec2 wish_axis = input.move_axis.clamped_unit();
    const Vec3 forward = build_forward_horizontal(input.yaw);
    const Vec3 right = build_right_horizontal(input.yaw);
    const Vec3 wish_dir = (forward * wish_axis.y + right * wish_axis.x).normalized_or_zero();

    const float target_speed = compute_max_horizontal_speed(input, next.stance, profile);
    const float target_vx = wish_dir.x * target_speed;
    const float target_vz = wish_dir.z * target_speed;

    const float accel = is_grounded
                            ? (wish_dir.length_sq() > 1e-4f ? profile.ground_acceleration : profile.ground_deceleration)
                            : profile.air_acceleration;

    const float max_delta_v = accel * dt;
    next.velocity.x = move_toward_f(current_state.velocity.x, target_vx, max_delta_v);
    next.velocity.z = move_toward_f(current_state.velocity.z, target_vz, max_delta_v);

    // Vertical integration.
    bool grounded = is_grounded;
    if (grounded && input.has_button(InputButton::kJump) && next.stance == PlayerStance::Standing) {
        next.velocity.y = profile.jump_velocity;
        grounded = false;
    } else if (grounded && next.velocity.y < 0.0f) {
        next.velocity.y = 0.0f;
    }

    if (!grounded) {
        next.velocity.y -= profile.gravity * dt;
    }

    next.position.x = current_state.position.x + next.velocity.x * dt;
    next.position.y = current_state.position.y + next.velocity.y * dt;
    next.position.z = current_state.position.z + next.velocity.z * dt;

    if (next.position.y <= floor_y) {
        next.position.y = floor_y;
        if (next.velocity.y < 0.0f) {
            next.velocity.y = 0.0f;
        }
        grounded = true;
    }

    if (grounded) {
        next.flags |= PlayerStateFlag::kGrounded;
    } else {
        next.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kGrounded);
    }

    return next;
}

MovementValidationResult validate_movement_transition(
    const PlayerStateSnapshot& prev_state,
    const PlayerStateSnapshot& claimed_next_state,
    const InputFrame& input,
    const MovementProfileData& profile,
    bool was_grounded,
    float floor_y
) noexcept {
    MovementValidationResult result{};

    if (!prev_state.is_finite_and_valid() || !claimed_next_state.is_finite_and_valid() ||
        !std::isfinite(input.delta) || !input.move_axis.is_finite() ||
        !std::isfinite(input.yaw) || !std::isfinite(input.pitch)) {
        result.valid = false;
        result.reason = MovementRejectReason::NonFiniteInput;
        result.authoritative_state = prev_state;
        return result;
    }

    if (input.delta < kMinDeltaTolerance || input.delta > kMaxDeltaTolerance) {
        result.valid = false;
        result.reason = MovementRejectReason::InvalidDelta;
        result.authoritative_state = prev_state;
        return result;
    }

    if (!input.is_finite_and_valid()) {
        result.valid = false;
        result.reason = MovementRejectReason::NonFiniteInput;
        result.authoritative_state = prev_state;
        return result;
    }

    if (!prev_state.is_alive()) {
        result.valid = false;
        result.reason = MovementRejectReason::DeadPlayerAction;
        result.authoritative_state = prev_state;
        return result;
    }

    const PlayerStateSnapshot expected = simulate_movement_step(prev_state, input, profile, was_grounded, floor_y);
    result.authoritative_state = expected;

    const float claimed_horiz_speed = std::sqrt(
        claimed_next_state.velocity.x * claimed_next_state.velocity.x +
        claimed_next_state.velocity.z * claimed_next_state.velocity.z
    );
    const float max_allowed_speed = profile.sprint_speed * profile.max_speed_tolerance;
    result.speed_mps = claimed_horiz_speed;

    if (claimed_horiz_speed > max_allowed_speed) {
        result.valid = false;
        result.reason = MovementRejectReason::SpeedExceeded;
        result.position_error_m = (claimed_next_state.position - expected.position).length();
        return result;
    }

    const float pos_error = (claimed_next_state.position - expected.position).length();
    result.position_error_m = pos_error;

    if (pos_error > profile.position_reconciliation_tolerance) {
        result.valid = false;
        result.reason = MovementRejectReason::PositionMismatch;
        return result;
    }

    result.valid = true;
    result.reason = MovementRejectReason::None;
    return result;
}

float compute_effective_spread_rad(
    const WeaponDataConfig& weapon,
    const PlayerStateSnapshot& shooter_state
) noexcept {
    float spread = shooter_state.is_ads() ? weapon.ads_spread_rad : weapon.base_spread_rad;
    if (shooter_state.stance == PlayerStance::Crouching || shooter_state.stance == PlayerStance::Prone) {
        spread *= weapon.crouch_spread_multiplier;
    }
    const float horiz_speed = std::sqrt(
        shooter_state.velocity.x * shooter_state.velocity.x +
        shooter_state.velocity.z * shooter_state.velocity.z
    );
    const float speed_factor = clamp_f(horiz_speed / 5.0f, 0.0f, 1.0f);
    spread += weapon.move_spread_penalty_rad * speed_factor;
    return spread < 0.0f ? 0.0f : spread;
}

Vec3 compute_deterministic_spread_direction(
    const Vec3& normalized_aim_dir,
    float spread_rad,
    std::uint32_t seed
) noexcept {
    const Vec3 fwd = normalized_aim_dir.normalized_or_zero();
    if (fwd.length_sq() <= 0.5f || spread_rad <= 1e-7f) {
        return fwd;
    }

    // Build deterministic orthonormal basis (right, up, fwd).
    const Vec3 ref_up = (std::fabs(fwd.y) < 0.99f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 right = fwd.cross(ref_up).normalized_or_zero();
    const Vec3 up = right.cross(fwd).normalized_or_zero();

    DeterministicRng rng(seed);
    const float u = rng.next_unit_float();
    const float v = rng.next_unit_float();

    const float theta = kTwoPi * u;
    const float radius = std::sqrt(v) * std::tan(clamp_f(spread_rad, 0.0f, 0.45f));

    return (fwd + right * (std::cos(theta) * radius) + up * (std::sin(theta) * radius)).normalized_or_zero();
}

BallisticState simulate_ballistic_step(
    const BallisticState& current,
    const WeaponDataConfig& weapon,
    float dt
) noexcept {
    BallisticState next = current;
    if (!current.active || dt <= 0.0f) {
        return next;
    }

    const float speed = current.velocity.length();
    const Vec3 drag_accel = current.velocity * (-weapon.drag_coefficient * speed);
    const Vec3 gravity_accel{0.0f, -kGravity * weapon.gravity_scale, 0.0f};

    next.velocity = current.velocity + (drag_accel + gravity_accel) * dt;
    const Vec3 delta_pos = (current.velocity + next.velocity) * (0.5f * dt);
    next.position = current.position + delta_pos;
    next.distance_traveled_m += delta_pos.length();
    next.age_seconds += dt;

    if (next.distance_traveled_m >= weapon.max_range_m) {
        next.active = false;
    }

    return next;
}

FireValidationResult validate_fire_event(
    const FireEventPacket& packet,
    const PlayerStateSnapshot& shooter_state,
    std::uint32_t last_fire_tick,
    bool has_fired_before,
    const WeaponDataConfig& weapon,
    const MovementProfileData& profile
) noexcept {
    FireValidationResult result{};

    if (!packet.is_finite_and_valid() || !shooter_state.is_finite_and_valid()) {
        result.reason = FireRejectReason::NonFinitePacket;
        return result;
    }

    if (!shooter_state.is_alive()) {
        result.reason = FireRejectReason::ShooterDead;
        return result;
    }

    if (has_fired_before) {
        const std::uint32_t min_interval = weapon.min_fire_interval_ticks();
        if (packet.tick < last_fire_tick || (packet.tick - last_fire_tick) < min_interval) {
            result.reason = FireRejectReason::FireRateExceeded;
            return result;
        }
    }

    const float eye_height = get_stance_eye_height(shooter_state.stance, profile);
    const Vec3 expected_eye = shooter_state.position + Vec3{0.0f, eye_height, 0.0f};
    if ((packet.muzzle_origin - expected_eye).length() > kMaxMuzzleEyeOffsetM) {
        result.reason = FireRejectReason::MuzzleOffsetInvalid;
        return result;
    }

    const float aim_len = packet.aim_direction.length();
    if (aim_len < 0.90f || aim_len > 1.10f) {
        result.reason = FireRejectReason::AimDirectionInvalid;
        return result;
    }

    const Vec3 normalized_aim = packet.aim_direction.normalized_or_zero();
    result.effective_spread_rad = compute_effective_spread_rad(weapon, shooter_state);
    result.effective_direction =
        compute_deterministic_spread_direction(normalized_aim, result.effective_spread_rad, packet.spread_seed);
    result.valid = true;
    result.reason = FireRejectReason::None;
    return result;
}

ShotResolutionResult resolve_deterministic_shot(
    const FireEventPacket& packet,
    const PlayerStateSnapshot& shooter_state,
    std::uint32_t last_fire_tick,
    bool has_fired_before,
    const WeaponDataConfig& weapon,
    const MovementProfileData& profile,
    std::uint32_t target_id,
    const PlayerStateSnapshot& target_state,
    float target_yaw_rad
) noexcept {
    ShotResolutionResult result{};

    const FireValidationResult fire_check =
        validate_fire_event(packet, shooter_state, last_fire_tick, has_fired_before, weapon, profile);
    if (!fire_check.valid) {
        result.fire_valid = false;
        result.reject_reason = fire_check.reason;
        return result;
    }

    result.fire_valid = true;

    if (!target_state.is_alive()) {
        return result;
    }

    BallisticState proj{};
    proj.position = packet.muzzle_origin;
    proj.velocity = fire_check.effective_direction * weapon.muzzle_velocity;
    proj.active = true;

    constexpr std::uint32_t kMaxBallisticSteps = 120u; // Up to 2.0 seconds of flight at 60 Hz.
    for (std::uint32_t step = 0u; step < kMaxBallisticSteps && proj.active; ++step) {
        const BallisticState next = simulate_ballistic_step(proj, weapon, kFixedDelta);
        const Vec3 seg = next.position - proj.position;
        const float seg_len = seg.length();
        if (seg_len > 1e-6f) {
            const Ray seg_ray{proj.position, seg * (1.0f / seg_len)};
            const HitboxRaycastResult hit =
                raycast_player_hitboxes(seg_ray, seg_len, target_state.position, target_yaw_rad, target_state.stance);
            if (hit.hit) {
                const float total_distance = proj.distance_traveled_m + hit.distance;
                const DamageCalculationResult dmg = compute_ballistic_damage(
                    weapon.base_damage,
                    weapon.min_damage_ratio,
                    weapon.damage_falloff_start_m,
                    weapon.damage_falloff_end_m,
                    total_distance,
                    hit.damage_multiplier,
                    weapon.headshot_multiplier,
                    hit.zone,
                    hit.armored,
                    weapon.armor_penetration,
                    target_state.hp,
                    target_state.armor
                );

                HitConfirmPacket confirm{};
                confirm.tick = packet.tick;
                confirm.shooter_id = packet.shooter_id;
                confirm.target_id = target_id;
                confirm.weapon_id = weapon.weapon_id;
                confirm.hitbox_zone = static_cast<std::uint8_t>(hit.zone);
                confirm.hit_flags = HitConfirmFlag::kNone;
                if (hit.zone == HitboxZone::Head) {
                    confirm.hit_flags |= HitConfirmFlag::kHeadshot;
                }
                if (dmg.armor_broken) {
                    confirm.hit_flags |= HitConfirmFlag::kArmorBreak;
                }
                if (dmg.killed) {
                    confirm.hit_flags |= HitConfirmFlag::kKill;
                }
                confirm.damage_applied = dmg.hp_damage;
                confirm.remaining_hp = dmg.new_hp;
                confirm.remaining_armor = dmg.new_armor;
                confirm.hit_position = hit.hit_position;
                confirm.hit_direction = fire_check.effective_direction;

                result.target_hit = true;
                result.hit_confirm = confirm;
                return result;
            }
        }
        proj = next;
    }

    return result;
}

BallisticTrajectoryValidationResult validate_ballistic_trajectory(
    const FireEventPacket& packet,
    const PlayerStateSnapshot& shooter_state,
    std::uint32_t last_fire_tick,
    bool has_fired_before,
    const WeaponDataConfig& weapon,
    const MovementProfileData& profile,
    const Vec3& claimed_hit_point,
    float max_hit_error_m
) noexcept {
    BallisticTrajectoryValidationResult result{};

    if (!claimed_hit_point.is_finite() || !std::isfinite(max_hit_error_m) || max_hit_error_m < 0.0f) {
        result.reject_reason = FireRejectReason::NonFinitePacket;
        return result;
    }

    const FireValidationResult fire_check =
        validate_fire_event(packet, shooter_state, last_fire_tick, has_fired_before, weapon, profile);
    if (!fire_check.valid) {
        result.fire_valid = false;
        result.reject_reason = fire_check.reason;
        return result;
    }

    result.fire_valid = true;

    BallisticState proj{};
    proj.position = packet.muzzle_origin;
    proj.velocity = fire_check.effective_direction * weapon.muzzle_velocity;
    proj.active = true;

    float best_dist_sq = std::numeric_limits<float>::infinity();
    float best_impact_dist = 0.0f;
    Vec3 best_point = proj.position;

    constexpr std::uint32_t kMaxBallisticSteps = 120u;
    for (std::uint32_t step = 0u; step < kMaxBallisticSteps && proj.active; ++step) {
        const BallisticState next = simulate_ballistic_step(proj, weapon, kFixedDelta);
        float seg_t = 0.0f;
        const Vec3 closest = closest_point_on_segment(proj.position, next.position, claimed_hit_point, seg_t);
        const float dist_sq = (claimed_hit_point - closest).length_sq();
        if (dist_sq < best_dist_sq) {
            best_dist_sq = dist_sq;
            best_point = closest;
            best_impact_dist = proj.distance_traveled_m + (next.position - proj.position).length() * seg_t;
        }
        proj = next;
    }

    result.closest_distance_m = std::isfinite(best_dist_sq) ? std::sqrt(best_dist_sq) : std::numeric_limits<float>::infinity();
    result.impact_distance_m = best_impact_dist;
    result.closest_point_on_trajectory = best_point;
    result.valid = (result.closest_distance_m <= max_hit_error_m);
    result.reject_reason = FireRejectReason::None;
    return result;
}

} // namespace eod
