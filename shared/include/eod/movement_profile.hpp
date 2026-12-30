#pragma once

#include "eod/simulation_constants.hpp"

namespace eod {

struct MovementProfileData {
    // Base ground speeds (m/s).
    float walk_speed{4.8f};
    float sprint_speed{7.2f};
    float crouch_speed{2.6f};
    float tactical_walk_speed{2.9f};
    float ads_speed_multiplier{0.62f};

    // Tactical sprint (burst sprint with stamina budget).
    float tactical_sprint_speed{8.4f};
    float tactical_sprint_duration{3.5f};
    float tactical_sprint_recharge_rate{0.85f};

    // Ground & air acceleration.
    float ground_acceleration{28.0f};
    float ground_deceleration{24.0f};
    float air_acceleration{6.5f};
    float air_strafe_max_speed{2.4f};
    float air_drag{0.35f};

    // Jump & coyote time / jump buffering.
    float jump_velocity{4.8f};
    float gravity{kGravity};
    float max_slope_degrees{46.0f};
    float coyote_time_sec{0.12f};
    float jump_buffer_sec{0.10f};

    // Slide (speed decay curve + steering + cooldown).
    float slide_entry_min_speed{5.8f};
    float slide_initial_speed{9.2f};
    float slide_min_exit_speed{2.4f};
    float slide_duration_sec{0.85f};
    float slide_decay_exponent{1.65f};
    float slide_steer_rate{1.8f};
    float slide_cooldown_sec{0.65f};
    float sliding_height{0.92f};
    float sliding_eye_height{0.72f};

    // Capsule dimensions & smooth ceiling-safe transition.
    float capsule_radius{0.34f};
    float standing_height{1.80f};
    float crouching_height{1.22f};
    float standing_eye_height{1.62f};
    float crouching_eye_height{1.05f};
    float capsule_transition_speed{10.0f};
    float ceiling_clearance_margin{0.05f};

    // Automatic Mantle / Vault (dual frontal raycast probe).
    float mantle_lower_ray_height{0.55f};
    float mantle_upper_ray_height{1.55f};
    float mantle_probe_distance{0.85f};
    float mantle_min_height{0.45f};
    float mantle_max_height{1.45f};
    float mantle_duration_sec{0.38f};
    float vault_duration_sec{0.30f};
    float mantle_forward_offset{0.55f};
    float vault_forward_offset{1.15f};
    float mantle_max_approach_dot{-0.45f};

    // Server validation / reconciliation tolerances.
    float max_speed_tolerance{kMaxAllowedSpeedTolerance};
    float position_reconciliation_tolerance{kReconciliationPosTolerance};

    static constexpr MovementProfileData make_tactical_default() noexcept {
        return MovementProfileData{};
    }
};

} // namespace eod
