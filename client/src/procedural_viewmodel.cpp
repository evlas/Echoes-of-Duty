#include "procedural_viewmodel.hpp"

#include "eod/simulation_constants.hpp"

#include <cmath>

namespace eod::client {

namespace {

inline constexpr float kMaxFrameDt = 0.05f;
inline constexpr float kMaxSubstepDt = 1.0f / 120.0f;
inline constexpr float kDegToRad = kPi / 180.0f;

} // namespace

float SpringDamperFloat::step(float target, float dt) noexcept {
    if (!std::isfinite(dt) || dt <= 0.0f) {
        return value_;
    }
    if (!std::isfinite(target)) {
        return value_;
    }

    float remaining = clamp_f(dt, 0.0f, kMaxFrameDt);
    while (remaining > 1e-6f) {
        const float h = remaining > kMaxSubstepDt ? kMaxSubstepDt : remaining;
        const float force = (target - value_) * stiffness_ - velocity_ * damping_;
        velocity_ += force * h;
        value_ += velocity_ * h;
        remaining -= h;
    }
    return value_;
}

ProceduralViewmodelSolver::ProceduralViewmodelSolver(const ProceduralViewmodelConfig& cfg) noexcept
    : cfg_(cfg) {
    reset();
}

void ProceduralViewmodelSolver::reset() noexcept {
    bob_phase_ = 0.0f;
    idle_phase_ = 0.0f;

    ads_spring_.configure(cfg_.ads_stiffness, cfg_.ads_damping);
    ads_spring_.reset(0.0f);

    world_fov_spring_.configure(cfg_.fov_stiffness, cfg_.fov_damping);
    world_fov_spring_.reset(cfg_.world_fov_hip);

    viewmodel_fov_spring_.configure(cfg_.fov_stiffness, cfg_.fov_damping);
    viewmodel_fov_spring_.reset(cfg_.viewmodel_fov_hip);

    sway_pos_spring_.configure(cfg_.sway_pos_stiffness, cfg_.sway_pos_damping);
    sway_pos_spring_.reset({});

    sway_rot_spring_.configure(cfg_.sway_rot_stiffness, cfg_.sway_rot_damping);
    sway_rot_spring_.reset({});

    head_bob_pos_spring_.configure(cfg_.head_bob_stiffness, cfg_.head_bob_damping);
    head_bob_pos_spring_.reset({});

    head_bob_rot_spring_.configure(cfg_.head_bob_stiffness, cfg_.head_bob_damping);
    head_bob_rot_spring_.reset({});

    weapon_bob_pos_spring_.configure(cfg_.weapon_bob_stiffness, cfg_.weapon_bob_damping);
    weapon_bob_pos_spring_.reset({});

    weapon_bob_rot_spring_.configure(cfg_.weapon_bob_stiffness, cfg_.weapon_bob_damping);
    weapon_bob_rot_spring_.reset({});

    recoil_pos_spring_.configure(cfg_.recoil_pos_stiffness, cfg_.recoil_pos_damping);
    recoil_pos_spring_.reset({});

    recoil_rot_spring_.configure(cfg_.recoil_rot_stiffness, cfg_.recoil_rot_damping);
    recoil_rot_spring_.reset({});

    camera_recoil_rot_spring_.configure(cfg_.camera_recoil_stiffness, cfg_.camera_recoil_damping);
    camera_recoil_rot_spring_.reset({});

    flinch_rot_spring_.configure(210.0f, 18.0f);
    flinch_rot_spring_.reset({});
    suppression_level_ = 0.0f;

    landing_spring_.configure(cfg_.landing_stiffness, cfg_.landing_damping);
    landing_spring_.reset(0.0f);

    pose_pos_spring_.configure(cfg_.pose_pos_stiffness, cfg_.pose_pos_damping);
    pose_pos_spring_.reset({});

    pose_rot_spring_.configure(cfg_.pose_rot_stiffness, cfg_.pose_rot_damping);
    pose_rot_spring_.reset({});
}

void ProceduralViewmodelSolver::apply_recoil(float kick_z, float pitch_rad, float yaw_rad, float roll_rad) noexcept {
    const float ads_scale = lerp_f(1.0f, cfg_.ads_recoil_multiplier, clamp_f(ads_spring_.value(), 0.0f, 1.0f));
    const float safe_kick = clamp_f(kick_z, 0.0f, 0.15f) * ads_scale;
    const float safe_pitch = clamp_f(pitch_rad, -0.25f, 0.25f) * ads_scale;
    const float safe_yaw = clamp_f(yaw_rad, -0.15f, 0.15f) * ads_scale;
    const float safe_roll = clamp_f(roll_rad, -0.20f, 0.20f) * ads_scale;

    // Immediate kickback along +Z (toward camera) plus controlled pitch/roll impulses.
    recoil_pos_spring_.add_impulse({0.0f, safe_kick * 0.18f, safe_kick * 22.0f});
    recoil_rot_spring_.add_impulse({safe_pitch * 18.0f, safe_yaw * 10.0f, safe_roll * 16.0f});
    camera_recoil_rot_spring_.add_impulse({safe_pitch * 9.0f, safe_yaw * 4.5f, safe_roll * 4.0f});
}

void ProceduralViewmodelSolver::apply_landing_impulse(float impact_speed) noexcept {
    const float clamped = clamp_f(impact_speed, 0.0f, 14.0f);
    landing_spring_.add_impulse(-clamped * 0.18f);
}

void ProceduralViewmodelSolver::apply_damage_flinch(
    const Vec3& hit_dir_local,
    float damage_amount,
    bool is_headshot
) noexcept {
    const float weight = clamp_f(damage_amount / 35.0f, 0.25f, 1.8f) * (is_headshot ? 1.5f : 1.0f);
    const Vec3 dir = hit_dir_local.normalized_or_zero();
    // Kick camera away from incoming round direction (pitch + roll punch).
    flinch_rot_spring_.add_impulse({
        (dir.z >= 0.0f ? -0.55f : 0.65f) * weight,
        dir.x * 0.35f * weight,
        -dir.x * 0.85f * weight,
    });
    apply_suppression(clamp_f(0.28f * weight, 0.15f, 0.9f));
}

void ProceduralViewmodelSolver::apply_suppression(float intensity) noexcept {
    suppression_level_ = clamp_f(suppression_level_ + intensity, 0.0f, 1.0f);
}

ProceduralViewmodelOutput ProceduralViewmodelSolver::update(const ProceduralViewmodelInput& input) noexcept {
    const float dt = clamp_f(std::isfinite(input.dt) ? input.dt : 0.0f, 0.0f, kMaxFrameDt);

    // 1. ADS transition spring (disabled during TacticalSprint/Slide/Mantle/Vault).
    const bool block_ads = input.movement_state == MovementState::TacticalSprint ||
                           input.movement_state == MovementState::Slide ||
                           input.movement_state == MovementState::Mantle ||
                           input.movement_state == MovementState::Vault;
    const float ads_target = (input.is_ads && !block_ads) ? 1.0f : 0.0f;
    const float ads_alpha = clamp_f(ads_spring_.step(ads_target, dt), 0.0f, 1.0f);

    // 2. Independent World & Viewmodel FOV targets.
    float target_world_fov = lerp_f(cfg_.world_fov_hip, cfg_.world_fov_ads, ads_alpha);
    float target_vm_fov = lerp_f(cfg_.viewmodel_fov_hip, cfg_.viewmodel_fov_ads, ads_alpha);
    if (input.movement_state == MovementState::TacticalSprint) {
        target_world_fov += cfg_.tactical_sprint_fov_boost;
    } else if (input.movement_state == MovementState::Slide) {
        target_world_fov += cfg_.slide_fov_boost;
    }

    // 3. Weapon sway driven by camera look inertia (attenuated during ADS).
    const float sway_scale = lerp_f(1.0f, cfg_.ads_sway_multiplier, ads_alpha);
    const Vec3 sway_pos_target{
        clamp_f(-input.look_delta.x * cfg_.sway_pos_scale, -cfg_.sway_max_pos, cfg_.sway_max_pos) * sway_scale,
        clamp_f(input.look_delta.y * cfg_.sway_pos_scale, -cfg_.sway_max_pos, cfg_.sway_max_pos) * sway_scale,
        0.0f,
    };
    const Vec3 sway_rot_target{
        clamp_f(input.look_delta.y * cfg_.sway_rot_scale, -cfg_.sway_max_rot, cfg_.sway_max_rot) * sway_scale,
        clamp_f(-input.look_delta.x * cfg_.sway_rot_scale, -cfg_.sway_max_rot, cfg_.sway_max_rot) * sway_scale,
        clamp_f((-input.look_delta.x * 0.25f - input.strafe_input * cfg_.strafe_roll_rad), -cfg_.sway_max_rot, cfg_.sway_max_rot) * sway_scale,
    };

    // 4. State-linked head & weapon bobbing (Lissajous figure-eight).
    float bob_freq = 0.0f;
    float head_amp_x = 0.0f;
    float head_amp_y = 0.0f;
    float head_roll_amp = 0.0f;
    float vm_amp_x = 0.0f;
    float vm_amp_y = 0.0f;
    float vm_roll_amp = 0.0f;
    float target_head_roll = 0.0f;
    Vec3 pose_pos_target{};
    Vec3 pose_rot_target{};

    switch (input.movement_state) {
    case MovementState::Walk:
        bob_freq = 8.8f;
        head_amp_x = 0.012f;
        head_amp_y = 0.022f;
        head_roll_amp = 0.008f;
        vm_amp_x = 0.010f;
        vm_amp_y = 0.012f;
        vm_roll_amp = 0.016f;
        break;
    case MovementState::TacticalWalk:
    case MovementState::Crouch:
        bob_freq = 6.2f;
        head_amp_x = 0.007f;
        head_amp_y = 0.012f;
        head_roll_amp = 0.005f;
        vm_amp_x = 0.006f;
        vm_amp_y = 0.008f;
        vm_roll_amp = 0.010f;
        break;
    case MovementState::Sprint:
        bob_freq = 12.2f;
        head_amp_x = 0.024f;
        head_amp_y = 0.042f;
        head_roll_amp = 0.018f;
        vm_amp_x = 0.020f;
        vm_amp_y = 0.024f;
        vm_roll_amp = 0.035f;
        pose_pos_target = {-0.03f, -0.02f, 0.02f};
        pose_rot_target = {-6.0f * kDegToRad, 10.0f * kDegToRad, 6.0f * kDegToRad};
        break;
    case MovementState::TacticalSprint:
        bob_freq = 14.0f;
        head_amp_x = 0.032f;
        head_amp_y = 0.055f;
        head_roll_amp = 0.026f;
        vm_amp_x = 0.028f;
        vm_amp_y = 0.032f;
        vm_roll_amp = 0.048f;
        pose_pos_target = {-0.045f, 0.045f, 0.04f};
        pose_rot_target = {14.0f * kDegToRad, 8.0f * kDegToRad, 14.0f * kDegToRad};
        break;
    case MovementState::Slide:
        target_head_roll = -7.5f * kDegToRad;
        pose_pos_target = {0.035f, -0.04f, 0.025f};
        pose_rot_target = {-4.0f * kDegToRad, 6.0f * kDegToRad, -22.0f * kDegToRad};
        break;
    case MovementState::Mantle:
    case MovementState::Vault:
        pose_pos_target = {0.0f, -0.09f, 0.06f};
        pose_rot_target = {-18.0f * kDegToRad, 0.0f, 8.0f * kDegToRad};
        break;
    case MovementState::Airborne:
        pose_pos_target = {0.0f, -0.015f, 0.01f};
        break;
    case MovementState::Idle:
    default:
        break;
    }

    idle_phase_ += dt * 1.45f;
    if (idle_phase_ > kTwoPi) {
        idle_phase_ -= kTwoPi;
    }

    const float bob_scale = lerp_f(1.0f, cfg_.ads_bob_multiplier, ads_alpha);
    Vec3 head_bob_pos_target{0.0f, std::sin(idle_phase_) * 0.0025f * bob_scale, 0.0f};
    Vec3 head_bob_rot_target{0.0f, 0.0f, target_head_roll};
    Vec3 vm_bob_pos_target{
        std::cos(idle_phase_ * 0.5f) * 0.0018f * bob_scale,
        std::sin(idle_phase_) * 0.0028f * bob_scale,
        0.0f,
    };
    Vec3 vm_bob_rot_target{};

    if (bob_freq > 0.0f && input.horiz_speed > 0.1f) {
        const float speed_weight = clamp_f(input.horiz_speed / 4.8f, 0.25f, 1.35f);
        bob_phase_ += dt * bob_freq;
        if (bob_phase_ > kTwoPi * 4.0f) {
            bob_phase_ -= kTwoPi * 4.0f;
        }
        const float s = std::sin(bob_phase_);
        const float c = std::cos(bob_phase_ * 0.5f);

        head_bob_pos_target.x += c * head_amp_x * bob_scale * speed_weight;
        head_bob_pos_target.y += s * head_amp_y * bob_scale * speed_weight;
        head_bob_rot_target.z += c * head_roll_amp * bob_scale * speed_weight;

        vm_bob_pos_target.x += c * vm_amp_x * bob_scale * speed_weight;
        vm_bob_pos_target.y += std::fabs(s) * vm_amp_y * bob_scale * speed_weight;
        vm_bob_rot_target.z += c * vm_roll_amp * bob_scale * speed_weight;
    }

    // 5. Advance all damped springs.
    const float world_fov = world_fov_spring_.step(target_world_fov, dt);
    const float vm_fov = viewmodel_fov_spring_.step(target_vm_fov, dt);

    const Vec3 sway_pos = sway_pos_spring_.step(sway_pos_target, dt);
    const Vec3 sway_rot = sway_rot_spring_.step(sway_rot_target, dt);

    const Vec3 head_bob_pos = head_bob_pos_spring_.step(head_bob_pos_target, dt);
    const Vec3 head_bob_rot = head_bob_rot_spring_.step(head_bob_rot_target, dt);

    const Vec3 vm_bob_pos = weapon_bob_pos_spring_.step(vm_bob_pos_target, dt);
    const Vec3 vm_bob_rot = weapon_bob_rot_spring_.step(vm_bob_rot_target, dt);

    const Vec3 recoil_pos = recoil_pos_spring_.step({}, dt);
    const Vec3 recoil_rot = recoil_rot_spring_.step({}, dt);
    const Vec3 cam_recoil_rot = camera_recoil_rot_spring_.step({}, dt);
    const Vec3 flinch_rot = flinch_rot_spring_.step({}, dt);
    suppression_level_ = clamp_f(suppression_level_ - 1.6f * dt, 0.0f, 1.0f);

    const float land_dip = landing_spring_.step(0.0f, dt);

    const Vec3 pose_pos = pose_pos_spring_.step(pose_pos_target, dt);
    const Vec3 pose_rot = pose_rot_spring_.step(pose_rot_target, dt);

    // 6. Compose final interpolated transforms.
    ProceduralViewmodelOutput out{};
    out.world_fov = world_fov - suppression_level_ * 2.5f;
    out.viewmodel_fov = vm_fov;
    out.ads_alpha = ads_alpha;
    out.suppression_level = suppression_level_;

    out.head_offset_pos = {
        head_bob_pos.x,
        head_bob_pos.y + land_dip * 0.65f,
        head_bob_pos.z,
    };
    out.head_offset_rot = head_bob_rot + cam_recoil_rot + flinch_rot;

    const Vec3 base_pos = lerp_v3(cfg_.hip_position, cfg_.ads_position, ads_alpha);
    const Vec3 base_rot = lerp_v3(cfg_.hip_rotation, cfg_.ads_rotation, ads_alpha);

    out.weapon_local_pos = base_pos + pose_pos + sway_pos + vm_bob_pos + recoil_pos + Vec3{0.0f, land_dip * 0.45f, 0.0f};
    out.weapon_local_rot = base_rot + pose_rot + sway_rot + vm_bob_rot + recoil_rot;
    return out;
}

// --- CameraRecoilPatternTracker ---

void CameraRecoilPatternTracker::reset() noexcept {
    shot_index_ = 0u;
    time_since_shot_ = 1.0f;
    target_offset_ = {};
    current_offset_ = {};
}

void CameraRecoilPatternTracker::apply_shot(const WeaponDataConfig& weapon, float ads_scale) noexcept {
    const Vec2 kick = weapon.get_recoil_pattern_kick(shot_index_);
    const float s = clamp_f(ads_scale, 0.1f, 1.5f);
    target_offset_.x = clamp_f(target_offset_.x + kick.x * s, -0.35f, 0.35f);
    target_offset_.y = clamp_f(target_offset_.y + kick.y * s, -0.05f, 0.45f);
    time_since_shot_ = 0.0f;
    ++shot_index_;
}

void CameraRecoilPatternTracker::apply_manual_mouse_compensation(float delta_yaw_rad, float delta_pitch_rad) noexcept {
    // When the player pulls down against upward recoil, shrink the recovery target so
    // stopping fire does not snap the crosshair downward past the player's corrected aim.
    if (delta_pitch_rad < 0.0f && target_offset_.y > 0.0f) {
        const float cancel = -delta_pitch_rad;
        target_offset_.y = (target_offset_.y > cancel) ? (target_offset_.y - cancel) : 0.0f;
        current_offset_.y = (current_offset_.y > cancel) ? (current_offset_.y - cancel) : 0.0f;
    }
    if (std::fabs(delta_yaw_rad) > 0.0f && delta_yaw_rad * target_offset_.x < 0.0f) {
        if (std::fabs(delta_yaw_rad) >= std::fabs(target_offset_.x)) {
            target_offset_.x = 0.0f;
            current_offset_.x = 0.0f;
        } else {
            target_offset_.x += delta_yaw_rad;
            current_offset_.x += delta_yaw_rad;
        }
    }
}

Vec2 CameraRecoilPatternTracker::update(float dt, float recovery_speed) noexcept {
    const float safe_dt = clamp_f(std::isfinite(dt) ? dt : 0.0f, 0.0f, kMaxFrameDt);
    time_since_shot_ += safe_dt;

    // Begin smooth recovery shortly after firing stops.
    if (time_since_shot_ > 0.08f) {
        const float rec = 1.0f - std::exp(-clamp_f(recovery_speed, 0.5f, 40.0f) * safe_dt);
        target_offset_.x = lerp_f(target_offset_.x, 0.0f, rec);
        target_offset_.y = lerp_f(target_offset_.y, 0.0f, rec);
        if (target_offset_.length_sq() < 1e-6f) {
            target_offset_ = {};
            shot_index_ = 0u;
        }
    }

    const float snap = 1.0f - std::exp(-24.0f * safe_dt);
    current_offset_.x = lerp_f(current_offset_.x, target_offset_.x, snap);
    current_offset_.y = lerp_f(current_offset_.y, target_offset_.y, snap);
    return current_offset_;
}

} // namespace eod::client
