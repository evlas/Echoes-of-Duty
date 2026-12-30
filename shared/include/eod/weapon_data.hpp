#pragma once

#include "eod/hitboxes.hpp"
#include "eod/math_types.hpp"
#include "eod/simulation_constants.hpp"

#include <cmath>
#include <cstdint>

namespace eod {

struct WeaponDataConfig {
    std::uint16_t weapon_id{1u};
    float fire_rate_rpm{650.0f};
    float muzzle_velocity{880.0f};
    float base_damage{28.0f};
    float min_damage_ratio{0.55f};
    float damage_falloff_start_m{25.0f};
    float damage_falloff_end_m{85.0f};
    float damage_falloff_exponent{1.0f};
    float armor_penetration{0.62f};

    // Hitbox damage multipliers (Head, Torso, Stomach, Arms, Legs).
    float headshot_multiplier{2.5f};
    float torso_multiplier{1.0f};
    float stomach_multiplier{1.15f};
    float arms_multiplier{0.85f};
    float legs_multiplier{0.75f};

    // Hybrid ballistics & penetration (wallbang).
    float hitscan_threshold_m{25.0f};
    float penetration_power{1.0f};
    std::uint8_t max_penetrations{2u};

    float base_spread_rad{0.018f};
    float ads_spread_rad{0.0025f};
    float move_spread_penalty_rad{0.025f};
    float crouch_spread_multiplier{0.70f};

    // Camera recoil pattern & recovery.
    float recoil_pitch_rad{0.011f};
    float recoil_yaw_rad{0.004f};
    float recoil_recovery_speed{10.0f};
    float recoil_yaw_pattern_scale{1.0f};

    float drag_coefficient{0.0012f};
    float gravity_scale{1.0f};
    float max_range_m{300.0f};
    std::uint32_t magazine_size{30u};

    float bullet_gravity() const noexcept { return kGravity * gravity_scale; }

    float get_hitbox_multiplier(HitboxZone zone) const noexcept {
        switch (zone) {
        case HitboxZone::Head:
            return headshot_multiplier;
        case HitboxZone::Neck:
            return lerp_f(torso_multiplier, headshot_multiplier, 0.55f);
        case HitboxZone::UpperTorso:
            return torso_multiplier;
        case HitboxZone::LowerTorso:
            return stomach_multiplier;
        case HitboxZone::LeftArm:
        case HitboxZone::RightArm:
            return arms_multiplier;
        case HitboxZone::LeftLeg:
        case HitboxZone::RightLeg:
            return legs_multiplier;
        case HitboxZone::None:
        default:
            return 0.0f;
        }
    }

    float evaluate_damage_dropoff(float distance_m) const noexcept {
        if (damage_falloff_end_m <= damage_falloff_start_m || distance_m <= damage_falloff_start_m) {
            return 1.0f;
        }
        const float t = clamp_f(
            (distance_m - damage_falloff_start_m) / (damage_falloff_end_m - damage_falloff_start_m),
            0.0f,
            1.0f
        );
        const float curved = std::pow(t, damage_falloff_exponent > 0.1f ? damage_falloff_exponent : 1.0f);
        return lerp_f(1.0f, clamp_f(min_damage_ratio, 0.0f, 1.0f), curved);
    }

    // Deterministic per-shot camera recoil pattern (x = yaw_rad, y = pitch_rad).
    Vec2 get_recoil_pattern_kick(std::uint32_t shot_index) const noexcept {
        // First shots climb cleanly upward; sustained spray drifts slightly right then left.
        const float idx = static_cast<float>(shot_index);
        const float pitch_ramp = (shot_index < 3u) ? 1.0f : (shot_index < 12u ? 0.85f : 0.45f);
        const float yaw_wave = (shot_index < 2u)
                                   ? 0.0f
                                   : std::sin((idx - 1.5f) * 0.58f) * recoil_yaw_pattern_scale;
        return {yaw_wave * recoil_yaw_rad, pitch_ramp * recoil_pitch_rad};
    }

    // Minimum ticks required between consecutive shots at the fixed simulation rate.
    std::uint32_t min_fire_interval_ticks() const noexcept {
        if (fire_rate_rpm <= 0.0f) {
            return kPhysicsTickRate;
        }
        const float seconds_per_shot = 60.0f / fire_rate_rpm;
        const float ticks = seconds_per_shot * static_cast<float>(kPhysicsTickRate);
        const std::uint32_t rounded = static_cast<std::uint32_t>(std::floor(ticks + 0.0001f));
        return rounded < 1u ? 1u : rounded;
    }

    static constexpr WeaponDataConfig make_assault_rifle() noexcept {
        return WeaponDataConfig{};
    }

    static constexpr WeaponDataConfig make_smg() noexcept {
        WeaponDataConfig cfg{};
        cfg.weapon_id = 2u;
        cfg.fire_rate_rpm = 900.0f;
        cfg.muzzle_velocity = 410.0f;
        cfg.base_damage = 21.0f;
        cfg.min_damage_ratio = 0.42f;
        cfg.damage_falloff_start_m = 12.0f;
        cfg.damage_falloff_end_m = 42.0f;
        cfg.damage_falloff_exponent = 1.25f;
        cfg.armor_penetration = 0.45f;
        cfg.headshot_multiplier = 2.0f;
        cfg.torso_multiplier = 1.0f;
        cfg.stomach_multiplier = 1.1f;
        cfg.arms_multiplier = 0.85f;
        cfg.legs_multiplier = 0.72f;
        cfg.hitscan_threshold_m = 18.0f;
        cfg.penetration_power = 0.55f;
        cfg.max_penetrations = 1u;
        cfg.base_spread_rad = 0.022f;
        cfg.ads_spread_rad = 0.006f;
        cfg.move_spread_penalty_rad = 0.015f;
        cfg.crouch_spread_multiplier = 0.78f;
        cfg.recoil_pitch_rad = 0.007f;
        cfg.recoil_yaw_rad = 0.006f;
        cfg.recoil_recovery_speed = 12.0f;
        cfg.drag_coefficient = 0.0020f;
        cfg.gravity_scale = 1.0f;
        cfg.max_range_m = 150.0f;
        cfg.magazine_size = 32u;
        return cfg;
    }

    static constexpr WeaponDataConfig make_marksman_rifle() noexcept {
        WeaponDataConfig cfg{};
        cfg.weapon_id = 3u;
        cfg.fire_rate_rpm = 180.0f;
        cfg.muzzle_velocity = 960.0f;
        cfg.base_damage = 62.0f;
        cfg.min_damage_ratio = 0.72f;
        cfg.damage_falloff_start_m = 55.0f;
        cfg.damage_falloff_end_m = 160.0f;
        cfg.damage_falloff_exponent = 0.9f;
        cfg.armor_penetration = 0.85f;
        cfg.headshot_multiplier = 2.6f;
        cfg.torso_multiplier = 1.0f;
        cfg.stomach_multiplier = 1.2f;
        cfg.arms_multiplier = 0.9f;
        cfg.legs_multiplier = 0.8f;
        cfg.hitscan_threshold_m = 35.0f;
        cfg.penetration_power = 1.65f;
        cfg.max_penetrations = 3u;
        cfg.base_spread_rad = 0.030f;
        cfg.ads_spread_rad = 0.0008f;
        cfg.move_spread_penalty_rad = 0.045f;
        cfg.crouch_spread_multiplier = 0.65f;
        cfg.recoil_pitch_rad = 0.028f;
        cfg.recoil_yaw_rad = 0.005f;
        cfg.recoil_recovery_speed = 8.0f;
        cfg.drag_coefficient = 0.0008f;
        cfg.gravity_scale = 1.0f;
        cfg.max_range_m = 450.0f;
        cfg.magazine_size = 10u;
        return cfg;
    }

    static constexpr WeaponDataConfig make_sidearm() noexcept {
        WeaponDataConfig cfg{};
        cfg.weapon_id = 4u;
        cfg.fire_rate_rpm = 360.0f;
        cfg.muzzle_velocity = 360.0f;
        cfg.base_damage = 24.0f;
        cfg.min_damage_ratio = 0.50f;
        cfg.damage_falloff_start_m = 10.0f;
        cfg.damage_falloff_end_m = 35.0f;
        cfg.damage_falloff_exponent = 1.15f;
        cfg.armor_penetration = 0.35f;
        cfg.headshot_multiplier = 2.2f;
        cfg.torso_multiplier = 1.0f;
        cfg.stomach_multiplier = 1.1f;
        cfg.arms_multiplier = 0.85f;
        cfg.legs_multiplier = 0.75f;
        cfg.hitscan_threshold_m = 15.0f;
        cfg.penetration_power = 0.40f;
        cfg.max_penetrations = 1u;
        cfg.base_spread_rad = 0.020f;
        cfg.ads_spread_rad = 0.005f;
        cfg.move_spread_penalty_rad = 0.014f;
        cfg.crouch_spread_multiplier = 0.80f;
        cfg.recoil_pitch_rad = 0.013f;
        cfg.recoil_yaw_rad = 0.004f;
        cfg.recoil_recovery_speed = 13.0f;
        cfg.drag_coefficient = 0.0022f;
        cfg.gravity_scale = 1.0f;
        cfg.max_range_m = 120.0f;
        cfg.magazine_size = 15u;
        return cfg;
    }
};

} // namespace eod
