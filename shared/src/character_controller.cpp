#include "eod/character_controller.hpp"

#include "eod/simulation_constants.hpp"

#include <cmath>

namespace eod {

namespace {

inline float move_toward_f(float current, float target, float max_delta) noexcept {
    if (std::fabs(target - current) <= max_delta) {
        return target;
    }
    return current + ((target > current) ? max_delta : -max_delta);
}

inline Vec3 build_forward_horizontal(float yaw_rad) noexcept {
    return {-std::sin(yaw_rad), 0.0f, -std::cos(yaw_rad)};
}

inline Vec3 build_right_horizontal(float yaw_rad) noexcept {
    return {std::cos(yaw_rad), 0.0f, -std::sin(yaw_rad)};
}

inline float horiz_speed(const Vec3& v) noexcept {
    return std::sqrt(v.x * v.x + v.z * v.z);
}

inline float compute_max_allowed_speed_for_state(
    MovementState state,
    const MovementProfileData& profile
) noexcept {
    float cap = profile.tactical_sprint_speed;
    if (state == MovementState::Slide) {
        cap = (profile.slide_initial_speed > cap) ? profile.slide_initial_speed : cap;
    } else if (state == MovementState::Mantle || state == MovementState::Vault) {
        cap = 12.0f;
    }
    return cap * profile.max_speed_tolerance;
}

} // namespace

CharacterKinematicsState make_initial_character_state(
    const Vec3& spawn_pos,
    const MovementProfileData& profile
) noexcept {
    CharacterKinematicsState s{};
    s.snapshot.tick = 0u;
    s.snapshot.position = spawn_pos;
    s.snapshot.velocity = {0.0f, 0.0f, 0.0f};
    s.snapshot.stance = PlayerStance::Standing;
    s.snapshot.flags = PlayerStateFlag::kGrounded | PlayerStateFlag::kAlive;
    s.snapshot.hp = 100.0f;
    s.snapshot.armor = 100.0f;
    s.movement_state = MovementState::Idle;
    s.current_capsule_height = profile.standing_height;
    s.current_eye_height = profile.standing_eye_height;
    s.tactical_sprint_stamina = profile.tactical_sprint_duration;
    s.was_grounded = true;
    return s;
}

float evaluate_slide_speed(
    float progress_01,
    float initial_speed,
    const MovementProfileData& profile
) noexcept {
    const float t = clamp_f(progress_01, 0.0f, 1.0f);
    const float remaining = 1.0f - t;
    const float curve = std::pow(remaining, profile.slide_decay_exponent > 0.1f ? profile.slide_decay_exponent : 1.0f);
    return lerp_f(profile.slide_min_exit_speed, initial_speed, curve);
}

bool can_trigger_mantle(
    const CharacterKinematicsState& state,
    const InputFrame& input,
    const CharacterEnvQuery& env,
    const MovementProfileData& profile,
    Vec3& out_target_pos,
    bool& out_is_vault
) noexcept {
    // Require dual frontal raycast pattern: lower hits obstacle, upper has free clearance.
    if (!env.lower_ray_hit || env.upper_ray_hit) {
        return false;
    }

    // Must be pushing forward towards the obstacle.
    if (input.move_axis.y <= 0.25f) {
        return false;
    }

    const Vec3 forward = build_forward_horizontal(input.yaw);
    const Vec3 wall_normal_flat = Vec3{env.lower_ray_normal.x, 0.0f, env.lower_ray_normal.z}.normalized_or_zero();
    if (wall_normal_flat.length_sq() > 0.25f) {
        if (forward.dot(wall_normal_flat) > profile.mantle_max_approach_dot) {
            return false;
        }
    }

    const float base_y = state.snapshot.position.y;
    const float ledge_top_y = env.has_ledge_top ? env.ledge_top_y : (base_y + profile.mantle_lower_ray_height + 0.45f);
    const float obstacle_height = ledge_top_y - base_y;
    if (obstacle_height < profile.mantle_min_height || obstacle_height > profile.mantle_max_height) {
        return false;
    }

    out_is_vault = env.ledge_is_thin_vault;
    const float forward_offset = out_is_vault ? profile.vault_forward_offset : profile.mantle_forward_offset;
    const float landing_y = out_is_vault ? base_y : ledge_top_y;

    out_target_pos = {
        env.lower_ray_point.x + forward.x * forward_offset,
        landing_y,
        env.lower_ray_point.z + forward.z * forward_offset,
    };
    return true;
}

CharacterStepResult step_character_controller(
    const CharacterKinematicsState& current,
    const InputFrame& input,
    const CharacterEnvQuery& env,
    const MovementProfileData& profile
) noexcept {
    CharacterStepResult result{};
    CharacterKinematicsState next = current;
    next.snapshot.tick = current.snapshot.tick + 1u;

    const MovementState prev_state = current.movement_state;
    result.events.previous_state = prev_state;
    result.events.new_state = prev_state;

    if (!current.snapshot.is_alive() || !input.is_finite_and_valid()) {
        next.snapshot.velocity = {0.0f, 0.0f, 0.0f};
        result.next_state = next;
        return result;
    }

    const float dt = (input.delta > 0.0f) ? input.delta : kFixedDelta;
    const bool jump_pressed = input.has_button(InputButton::kJump);
    const bool jump_just_pressed = jump_pressed && !current.prev_jump_pressed;
    const bool crouch_pressed = input.has_button(InputButton::kCrouch);
    const bool crouch_just_pressed = crouch_pressed && !current.prev_crouch_pressed;
    const bool ads_pressed = input.has_button(InputButton::kAds);
    const bool walk_pressed = input.has_button(InputButton::kWalk);
    const bool sprint_pressed = input.has_button(InputButton::kSprint);
    const bool tac_sprint_pressed = input.has_button(InputButton::kTacticalSprint);

    next.prev_jump_pressed = jump_pressed;
    next.prev_crouch_pressed = crouch_pressed;

    if (ads_pressed) {
        next.snapshot.flags |= PlayerStateFlag::kAds;
    } else {
        next.snapshot.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kAds);
    }

    // Decrement cooldown timers.
    next.slide_cooldown_timer = (current.slide_cooldown_timer > dt) ? (current.slide_cooldown_timer - dt) : 0.0f;

    // 1. Active Mantle / Vault deterministic arc (gravity suspended).
    if (current.movement_state == MovementState::Mantle || current.movement_state == MovementState::Vault) {
        const float duration = current.mantle_duration > 0.01f ? current.mantle_duration : profile.mantle_duration_sec;
        next.mantle_timer = current.mantle_timer + dt;
        const float t = clamp_f(next.mantle_timer / duration, 0.0f, 1.0f);
        // Smoothstep horizontal progression + gentle vertical arc peak.
        const float smooth_t = t * t * (3.0f - 2.0f * t);
        Vec3 pos = lerp_v3(current.mantle_start_pos, current.mantle_target_pos, smooth_t);
        const float arc_height = (current.movement_state == MovementState::Vault) ? 0.35f : 0.18f;
        pos.y += std::sin(t * kPi) * arc_height;

        next.snapshot.velocity = (pos - current.snapshot.position) * (1.0f / dt);
        next.snapshot.position = pos;
        next.snapshot.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kGrounded);
        next.was_grounded = false;
        result.override_position = true;

        if (t >= 1.0f) {
            next.snapshot.position = current.mantle_target_pos;
            next.snapshot.velocity = {0.0f, 0.0f, 0.0f};
            next.snapshot.flags |= PlayerStateFlag::kGrounded;
            next.was_grounded = true;
            next.mantle_timer = 0.0f;
            next.movement_state = MovementState::Idle;
            next.coyote_timer = 0.0f;
        }

        result.events.new_state = next.movement_state;
        result.events.state_changed = (next.movement_state != prev_state);
        result.next_state = next;
        return result;
    }

    // 2. Coyote time & jump buffer updates.
    const bool grounded = env.is_grounded;
    if (grounded) {
        next.coyote_timer = profile.coyote_time_sec;
    } else {
        next.coyote_timer = (current.coyote_timer > dt) ? (current.coyote_timer - dt) : 0.0f;
    }

    if (jump_just_pressed) {
        next.jump_buffer_timer = profile.jump_buffer_sec;
    } else {
        next.jump_buffer_timer = (current.jump_buffer_timer > dt) ? (current.jump_buffer_timer - dt) : 0.0f;
    }

    // Detect landing event.
    if (!current.was_grounded && grounded && current.snapshot.velocity.y < -1.0f) {
        result.events.landed = true;
        result.events.landing_impact_speed = -current.snapshot.velocity.y;
    }

    // 3. Automatic Mantle / Vault trigger using dual frontal raycasts.
    Vec3 mantle_target{};
    bool is_vault = false;
    if (can_trigger_mantle(current, input, env, profile, mantle_target, is_vault)) {
        next.movement_state = is_vault ? MovementState::Vault : MovementState::Mantle;
        next.mantle_timer = 0.0f;
        next.mantle_duration = is_vault ? profile.vault_duration_sec : profile.mantle_duration_sec;
        next.mantle_start_pos = current.snapshot.position;
        next.mantle_target_pos = mantle_target;
        next.slide_timer = 0.0f;
        next.snapshot.velocity = {0.0f, 0.0f, 0.0f};
        next.snapshot.stance = PlayerStance::Standing;
        next.snapshot.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kGrounded);
        next.was_grounded = false;
        result.override_position = true;
        result.events.mantle_started = true;
        result.events.new_state = next.movement_state;
        result.events.state_changed = (next.movement_state != prev_state);
        result.next_state = next;
        return result;
    }

    // Horizontal wish direction.
    const Vec2 wish_axis = input.move_axis.clamped_unit();
    const Vec3 forward = build_forward_horizontal(input.yaw);
    const Vec3 right = build_right_horizontal(input.yaw);
    const Vec3 wish_dir = (forward * wish_axis.y + right * wish_axis.x).normalized_or_zero();
    const bool has_wish = wish_dir.length_sq() > 1e-4f;
    const float current_horiz = horiz_speed(current.snapshot.velocity);

    // 4. Slide entry / update / exit.
    bool sliding = (current.movement_state == MovementState::Slide);
    if (!sliding && grounded && crouch_just_pressed && next.slide_cooldown_timer <= 0.0f &&
        current_horiz >= profile.slide_entry_min_speed && !ads_pressed) {
        sliding = true;
        next.slide_timer = 0.0f;
        next.slide_direction = Vec3{current.snapshot.velocity.x, 0.0f, current.snapshot.velocity.z}.normalized_or_zero();
        if (next.slide_direction.length_sq() <= 0.25f) {
            next.slide_direction = forward;
        }
        next.slide_entry_speed = (current_horiz > profile.slide_initial_speed) ? current_horiz : profile.slide_initial_speed;
        result.events.slide_started = true;
        result.events.slide_direction = next.slide_direction;
        result.events.slide_initial_speed = next.slide_entry_speed;
    }

    if (sliding) {
        next.slide_timer += dt;
        const float progress = clamp_f(next.slide_timer / (profile.slide_duration_sec > 0.05f ? profile.slide_duration_sec : 0.85f), 0.0f, 1.0f);
        const float target_slide_speed = evaluate_slide_speed(progress, next.slide_entry_speed, profile);

        // Allow subtle lateral steering while preserving forward slide momentum.
        Vec3 steer_dir = next.slide_direction;
        if (has_wish) {
            steer_dir = (steer_dir + wish_dir * (profile.slide_steer_rate * dt)).normalized_or_zero();
        }
        next.slide_direction = steer_dir;
        next.snapshot.velocity.x = steer_dir.x * target_slide_speed;
        next.snapshot.velocity.z = steer_dir.z * target_slide_speed;

        const bool slide_cancelled_by_jump = (next.jump_buffer_timer > 0.0f && !env.ceiling_blocked);
        if (progress >= 1.0f || target_slide_speed <= profile.slide_min_exit_speed + 0.01f || !grounded || slide_cancelled_by_jump) {
            sliding = false;
            next.slide_timer = 0.0f;
            next.slide_cooldown_timer = profile.slide_cooldown_sec;
        }
    }

    // 5. Ceiling-safe stance resolution (never stand up into a low ceiling).
    const bool wants_crouch = crouch_pressed || sliding;
    const bool forced_crouch = env.ceiling_blocked && (current.current_capsule_height < profile.standing_height - 0.02f ||
                                                       current.snapshot.stance == PlayerStance::Crouching);
    const bool is_crouching = sliding || wants_crouch || forced_crouch;
    next.snapshot.stance = is_crouching ? PlayerStance::Crouching : PlayerStance::Standing;

    // 6. Smooth capsule height & eye height transition clamped to overhead clearance.
    float target_capsule_h = profile.standing_height;
    float target_eye_h = profile.standing_eye_height;
    if (sliding) {
        target_capsule_h = profile.sliding_height;
        target_eye_h = profile.sliding_eye_height;
    } else if (is_crouching) {
        target_capsule_h = profile.crouching_height;
        target_eye_h = profile.crouching_eye_height;
    }

    if (env.ceiling_blocked) {
        const float max_safe_h = env.max_available_height - profile.ceiling_clearance_margin;
        if (max_safe_h >= profile.sliding_height && target_capsule_h > max_safe_h) {
            target_capsule_h = max_safe_h;
            const float eye_ratio = profile.standing_eye_height / profile.standing_height;
            target_eye_h = target_capsule_h * eye_ratio;
        }
    }

    const float cap_step = profile.capsule_transition_speed * dt;
    next.current_capsule_height = move_toward_f(current.current_capsule_height, target_capsule_h, cap_step);
    next.current_eye_height = move_toward_f(current.current_eye_height, target_eye_h, cap_step);

    // 7. Horizontal ground / air locomotion (when not sliding).
    bool using_tactical_sprint = false;
    bool using_sprint = false;
    if (!sliding) {
        if (grounded) {
            float target_speed = profile.walk_speed;
            if (is_crouching) {
                target_speed = profile.crouch_speed;
            } else if (walk_pressed) {
                target_speed = profile.tactical_walk_speed;
            } else if (tac_sprint_pressed && wish_axis.y > 0.1f && !ads_pressed && current.tactical_sprint_stamina > 0.05f) {
                target_speed = profile.tactical_sprint_speed;
                using_tactical_sprint = true;
            } else if (sprint_pressed && wish_axis.y > 0.1f && !ads_pressed) {
                target_speed = profile.sprint_speed;
                using_sprint = true;
            }

            if (ads_pressed) {
                target_speed *= profile.ads_speed_multiplier;
            }

            const float target_vx = wish_dir.x * target_speed;
            const float target_vz = wish_dir.z * target_speed;
            const float accel = has_wish ? profile.ground_acceleration : profile.ground_deceleration;
            const float max_dv = accel * dt;

            next.snapshot.velocity.x = move_toward_f(current.snapshot.velocity.x, target_vx, max_dv);
            next.snapshot.velocity.z = move_toward_f(current.snapshot.velocity.z, target_vz, max_dv);
        } else {
            // Light arcade-tactical air-strafe: allow steering toward wish_dir up to air_strafe_max_speed
            // without granting infinite bunny-hop acceleration.
            if (has_wish) {
                const float current_proj = current.snapshot.velocity.x * wish_dir.x + current.snapshot.velocity.z * wish_dir.z;
                const float add_speed = profile.air_strafe_max_speed - current_proj;
                if (add_speed > 0.0f) {
                    float accel_speed = profile.air_acceleration * profile.air_strafe_max_speed * dt;
                    if (accel_speed > add_speed) {
                        accel_speed = add_speed;
                    }
                    next.snapshot.velocity.x += wish_dir.x * accel_speed;
                    next.snapshot.velocity.z += wish_dir.z * accel_speed;
                }
            }
            const float drag_factor = clamp_f(1.0f - profile.air_drag * dt, 0.0f, 1.0f);
            next.snapshot.velocity.x *= drag_factor;
            next.snapshot.velocity.z *= drag_factor;
        }
    }

    // Tactical sprint stamina consumption / recharge.
    if (using_tactical_sprint) {
        next.tactical_sprint_stamina = (current.tactical_sprint_stamina > dt) ? (current.tactical_sprint_stamina - dt) : 0.0f;
    } else {
        const float max_stam = profile.tactical_sprint_duration;
        next.tactical_sprint_stamina = clamp_f(
            current.tactical_sprint_stamina + profile.tactical_sprint_recharge_rate * dt,
            0.0f,
            max_stam
        );
    }

    // 8. Jump with Coyote Time & jump buffering.
    bool now_grounded = grounded;
    const bool can_jump = (grounded || next.coyote_timer > 0.0f) && !env.ceiling_blocked;
    if (next.jump_buffer_timer > 0.0f && can_jump) {
        next.snapshot.velocity.y = profile.jump_velocity;
        next.coyote_timer = 0.0f;
        next.jump_buffer_timer = 0.0f;
        now_grounded = false;
        sliding = false;
        result.events.jumped = true;
    } else if (now_grounded && next.snapshot.velocity.y < 0.0f) {
        next.snapshot.velocity.y = 0.0f;
    }

    if (!now_grounded) {
        next.snapshot.velocity.y -= profile.gravity * dt;
    }

    // 9. Position integration (external Jolt Physics move_and_slide handles actual collision when enabled).
    if (!env.use_external_collision) {
        next.snapshot.position.x = current.snapshot.position.x + next.snapshot.velocity.x * dt;
        next.snapshot.position.y = current.snapshot.position.y + next.snapshot.velocity.y * dt;
        next.snapshot.position.z = current.snapshot.position.z + next.snapshot.velocity.z * dt;

        if (next.snapshot.position.y <= env.floor_y) {
            if (!current.was_grounded && next.snapshot.velocity.y < -1.0f && !result.events.landed) {
                result.events.landed = true;
                result.events.landing_impact_speed = -next.snapshot.velocity.y;
            }
            next.snapshot.position.y = env.floor_y;
            if (next.snapshot.velocity.y < 0.0f) {
                next.snapshot.velocity.y = 0.0f;
            }
            now_grounded = true;
        }
    }

    if (now_grounded) {
        next.snapshot.flags |= PlayerStateFlag::kGrounded;
    } else {
        next.snapshot.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kGrounded);
    }
    next.was_grounded = now_grounded;

    // 10. Resolve canonical MovementState.
    if (!now_grounded) {
        next.movement_state = MovementState::Airborne;
    } else if (sliding) {
        next.movement_state = MovementState::Slide;
    } else if (is_crouching) {
        next.movement_state = MovementState::Crouch;
    } else if (horiz_speed(next.snapshot.velocity) < 0.15f) {
        next.movement_state = MovementState::Idle;
    } else if (using_tactical_sprint) {
        next.movement_state = MovementState::TacticalSprint;
    } else if (using_sprint) {
        next.movement_state = MovementState::Sprint;
    } else if (walk_pressed) {
        next.movement_state = MovementState::TacticalWalk;
    } else {
        next.movement_state = MovementState::Walk;
    }

    result.events.new_state = next.movement_state;
    result.events.state_changed = (next.movement_state != prev_state);
    result.next_state = next;
    return result;
}

CharacterValidationResult validate_character_step(
    const CharacterKinematicsState& prev_state,
    const PlayerStateSnapshot& claimed_next_snapshot,
    const InputFrame& input,
    const CharacterEnvQuery& env,
    const MovementProfileData& profile
) noexcept {
    CharacterValidationResult result{};

    if (!prev_state.snapshot.is_finite_and_valid() || !claimed_next_snapshot.is_finite_and_valid() ||
        !std::isfinite(input.delta) || !input.move_axis.is_finite() ||
        !std::isfinite(input.yaw) || !std::isfinite(input.pitch)) {
        result.valid = false;
        result.reason = CharacterRejectReason::NonFiniteInput;
        result.authoritative_state = prev_state;
        return result;
    }

    if (input.delta < kMinDeltaTolerance || input.delta > kMaxDeltaTolerance) {
        result.valid = false;
        result.reason = CharacterRejectReason::InvalidDelta;
        result.authoritative_state = prev_state;
        return result;
    }

    if (!input.is_finite_and_valid()) {
        result.valid = false;
        result.reason = CharacterRejectReason::NonFiniteInput;
        result.authoritative_state = prev_state;
        return result;
    }

    if (!prev_state.snapshot.is_alive()) {
        result.valid = false;
        result.reason = CharacterRejectReason::DeadPlayerAction;
        result.authoritative_state = prev_state;
        return result;
    }

    const CharacterStepResult step = step_character_controller(prev_state, input, env, profile);
    result.authoritative_state = step.next_state;
    result.events = step.events;

    const float claimed_spd = horiz_speed(claimed_next_snapshot.velocity);
    result.speed_mps = claimed_spd;

    const float max_allowed = compute_max_allowed_speed_for_state(step.next_state.movement_state, profile);
    if (claimed_spd > max_allowed) {
        result.valid = false;
        result.reason = CharacterRejectReason::SpeedExceeded;
        result.position_error_m = (claimed_next_snapshot.position - step.next_state.snapshot.position).length();
        return result;
    }

    const float pos_error = (claimed_next_snapshot.position - step.next_state.snapshot.position).length();
    result.position_error_m = pos_error;

    if (pos_error > profile.position_reconciliation_tolerance) {
        result.valid = false;
        result.reason = CharacterRejectReason::PositionMismatch;
        return result;
    }

    result.valid = true;
    result.reason = CharacterRejectReason::None;
    return result;
}

} // namespace eod
