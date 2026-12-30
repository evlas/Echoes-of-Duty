#pragma once

#include "eod/math_types.hpp"
#include "eod/net_packets.hpp"
#include "eod/weapon_data.hpp"

namespace eod::client {

// Frame-rate independent damped spring for scalar values using fixed substepping.
class SpringDamperFloat {
public:
    SpringDamperFloat() = default;
    SpringDamperFloat(float stiffness, float damping, float initial = 0.0f) noexcept
        : stiffness_(stiffness), damping_(damping), value_(initial) {}

    void configure(float stiffness, float damping) noexcept {
        stiffness_ = stiffness;
        damping_ = damping;
    }

    void reset(float value = 0.0f) noexcept {
        value_ = value;
        velocity_ = 0.0f;
    }

    void add_impulse(float impulse) noexcept { velocity_ += impulse; }

    float step(float target, float dt) noexcept;

    float value() const noexcept { return value_; }
    float velocity() const noexcept { return velocity_; }

private:
    float stiffness_{120.0f};
    float damping_{18.0f};
    float value_{0.0f};
    float velocity_{0.0f};
};

// Frame-rate independent damped spring for 3D vectors (positions or Euler radians).
class SpringDamperVec3 {
public:
    SpringDamperVec3() = default;
    SpringDamperVec3(float stiffness, float damping, const Vec3& initial = {}) noexcept
        : x_(stiffness, damping, initial.x),
          y_(stiffness, damping, initial.y),
          z_(stiffness, damping, initial.z) {}

    void configure(float stiffness, float damping) noexcept {
        x_.configure(stiffness, damping);
        y_.configure(stiffness, damping);
        z_.configure(stiffness, damping);
    }

    void reset(const Vec3& value = {}) noexcept {
        x_.reset(value.x);
        y_.reset(value.y);
        z_.reset(value.z);
    }

    void add_impulse(const Vec3& impulse) noexcept {
        x_.add_impulse(impulse.x);
        y_.add_impulse(impulse.y);
        z_.add_impulse(impulse.z);
    }

    Vec3 step(const Vec3& target, float dt) noexcept {
        return {x_.step(target.x, dt), y_.step(target.y, dt), z_.step(target.z, dt)};
    }

    Vec3 value() const noexcept { return {x_.value(), y_.value(), z_.value()}; }
    Vec3 velocity() const noexcept { return {x_.velocity(), y_.velocity(), z_.velocity()}; }

private:
    SpringDamperFloat x_{};
    SpringDamperFloat y_{};
    SpringDamperFloat z_{};
};

struct ProceduralViewmodelConfig {
    // Independent dual-camera FOV settings (World 90-105 deg, Viewmodel 65-75 deg).
    float world_fov_hip{95.0f};
    float world_fov_ads{72.0f};
    float viewmodel_fov_hip{70.0f};
    float viewmodel_fov_ads{56.0f};
    float tactical_sprint_fov_boost{8.0f};
    float slide_fov_boost{6.0f};

    // Hipfire & ADS local weapon transforms relative to CameraHeadPivot.
    Vec3 hip_position{0.22f, -0.20f, -0.44f};
    Vec3 ads_position{0.0f, -0.145f, -0.34f};
    Vec3 hip_rotation{};
    Vec3 ads_rotation{};

    // ADS reduction multipliers.
    float ads_sway_multiplier{0.22f};
    float ads_bob_multiplier{0.20f};
    float ads_recoil_multiplier{0.65f};

    // Sway tuning.
    float sway_pos_scale{0.18f};
    float sway_rot_scale{0.45f};
    float sway_max_pos{0.045f};
    float sway_max_rot{0.12f};
    float strafe_roll_rad{0.045f};

    // Damped spring stiffness/damping tuning.
    float ads_stiffness{190.0f};
    float ads_damping{26.0f};
    float sway_pos_stiffness{140.0f};
    float sway_pos_damping{18.0f};
    float sway_rot_stiffness{130.0f};
    float sway_rot_damping{17.0f};
    float head_bob_stiffness{120.0f};
    float head_bob_damping{18.0f};
    float weapon_bob_stiffness{145.0f};
    float weapon_bob_damping{20.0f};
    float recoil_pos_stiffness{260.0f};
    float recoil_pos_damping{22.0f};
    float recoil_rot_stiffness{220.0f};
    float recoil_rot_damping{20.0f};
    float camera_recoil_stiffness{180.0f};
    float camera_recoil_damping{19.0f};
    float landing_stiffness{140.0f};
    float landing_damping{15.0f};
    float pose_pos_stiffness{130.0f};
    float pose_pos_damping{20.0f};
    float pose_rot_stiffness{120.0f};
    float pose_rot_damping{19.0f};
    float fov_stiffness{150.0f};
    float fov_damping{24.0f};

    static constexpr ProceduralViewmodelConfig make_default() noexcept {
        return ProceduralViewmodelConfig{};
    }
};

struct ProceduralViewmodelInput {
    float dt{1.0f / 144.0f};
    MovementState movement_state{MovementState::Idle};
    float horiz_speed{0.0f};
    bool is_ads{false};
    Vec2 look_delta{};   // Accumulated mouse look delta in radians for this render frame.
    float strafe_input{0.0f}; // [-1, 1] horizontal movement input.
};

struct ProceduralViewmodelOutput {
    float world_fov{95.0f};
    float viewmodel_fov{70.0f};
    float ads_alpha{0.0f};
    float suppression_level{0.0f};
    Vec3 head_offset_pos{};
    Vec3 head_offset_rot{};
    Vec3 weapon_local_pos{};
    Vec3 weapon_local_rot{};
};

// Pure C++20 procedural FPS camera & viewmodel solver driven strictly in _process().
class ProceduralViewmodelSolver {
public:
    explicit ProceduralViewmodelSolver(const ProceduralViewmodelConfig& cfg = ProceduralViewmodelConfig::make_default()) noexcept;

    void reset() noexcept;
    void apply_recoil(float kick_z, float pitch_rad, float yaw_rad, float roll_rad) noexcept;
    void apply_landing_impulse(float impact_speed) noexcept;
    void apply_damage_flinch(const Vec3& hit_dir_local, float damage_amount, bool is_headshot) noexcept;
    void apply_suppression(float intensity) noexcept;

    ProceduralViewmodelOutput update(const ProceduralViewmodelInput& input) noexcept;

    const ProceduralViewmodelConfig& config() const noexcept { return cfg_; }

private:
    ProceduralViewmodelConfig cfg_{};

    float bob_phase_{0.0f};
    float idle_phase_{0.0f};

    SpringDamperFloat ads_spring_{};
    SpringDamperFloat world_fov_spring_{};
    SpringDamperFloat viewmodel_fov_spring_{};

    SpringDamperVec3 sway_pos_spring_{};
    SpringDamperVec3 sway_rot_spring_{};

    SpringDamperVec3 head_bob_pos_spring_{};
    SpringDamperVec3 head_bob_rot_spring_{};

    SpringDamperVec3 weapon_bob_pos_spring_{};
    SpringDamperVec3 weapon_bob_rot_spring_{};

    SpringDamperVec3 recoil_pos_spring_{};
    SpringDamperVec3 recoil_rot_spring_{};
    SpringDamperVec3 camera_recoil_rot_spring_{};
    SpringDamperVec3 flinch_rot_spring_{};
    float suppression_level_{0.0f};

    SpringDamperFloat landing_spring_{};

    SpringDamperVec3 pose_pos_spring_{};
    SpringDamperVec3 pose_rot_spring_{};
};

// Tracks deterministic camera recoil pattern (pitch/yaw) and smooth recovery after firing.
class CameraRecoilPatternTracker {
public:
    CameraRecoilPatternTracker() noexcept = default;

    void reset() noexcept;
    void apply_shot(const WeaponDataConfig& weapon, float ads_scale = 1.0f) noexcept;
    void apply_manual_mouse_compensation(float delta_yaw_rad, float delta_pitch_rad) noexcept;
    // Advances smooth recovery; returns current accumulated camera recoil offset (x=yaw, y=pitch).
    Vec2 update(float dt, float recovery_speed) noexcept;

    Vec2 offset() const noexcept { return current_offset_; }
    std::uint32_t shot_index() const noexcept { return shot_index_; }

private:
    std::uint32_t shot_index_{0u};
    float time_since_shot_{1.0f};
    Vec2 target_offset_{};
    Vec2 current_offset_{};
};

} // namespace eod::client
