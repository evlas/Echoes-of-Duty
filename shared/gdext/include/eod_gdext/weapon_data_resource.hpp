#pragma once

#include "eod/weapon_data.hpp"

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace eod {

class WeaponData : public godot::Resource {
    GDCLASS(WeaponData, godot::Resource)

private:
    WeaponDataConfig config_{WeaponDataConfig::make_assault_rifle()};

protected:
    static void _bind_methods();

public:
    WeaponData() = default;

    const WeaponDataConfig& to_config() const noexcept { return config_; }
    void from_config(const WeaponDataConfig& cfg) noexcept { config_ = cfg; }

    static godot::Ref<WeaponData> create_preset(const godot::String& preset_name);

    int get_weapon_id() const { return static_cast<int>(config_.weapon_id); }
    void set_weapon_id(int v) { config_.weapon_id = static_cast<std::uint16_t>(v < 0 ? 0 : v); }

    float get_fire_rate_rpm() const { return config_.fire_rate_rpm; }
    void set_fire_rate_rpm(float v) { config_.fire_rate_rpm = v; }

    float get_muzzle_velocity() const { return config_.muzzle_velocity; }
    void set_muzzle_velocity(float v) { config_.muzzle_velocity = v; }

    float get_base_damage() const { return config_.base_damage; }
    void set_base_damage(float v) { config_.base_damage = v; }

    float get_min_damage_ratio() const { return config_.min_damage_ratio; }
    void set_min_damage_ratio(float v) { config_.min_damage_ratio = v; }

    float get_damage_falloff_start_m() const { return config_.damage_falloff_start_m; }
    void set_damage_falloff_start_m(float v) { config_.damage_falloff_start_m = v; }

    float get_damage_falloff_end_m() const { return config_.damage_falloff_end_m; }
    void set_damage_falloff_end_m(float v) { config_.damage_falloff_end_m = v; }

    float get_armor_penetration() const { return config_.armor_penetration; }
    void set_armor_penetration(float v) { config_.armor_penetration = v; }

    float get_headshot_multiplier() const { return config_.headshot_multiplier; }
    void set_headshot_multiplier(float v) { config_.headshot_multiplier = v; }

    float get_torso_multiplier() const { return config_.torso_multiplier; }
    void set_torso_multiplier(float v) { config_.torso_multiplier = v; }

    float get_stomach_multiplier() const { return config_.stomach_multiplier; }
    void set_stomach_multiplier(float v) { config_.stomach_multiplier = v; }

    float get_arms_multiplier() const { return config_.arms_multiplier; }
    void set_arms_multiplier(float v) { config_.arms_multiplier = v; }

    float get_legs_multiplier() const { return config_.legs_multiplier; }
    void set_legs_multiplier(float v) { config_.legs_multiplier = v; }

    float get_damage_falloff_exponent() const { return config_.damage_falloff_exponent; }
    void set_damage_falloff_exponent(float v) { config_.damage_falloff_exponent = v; }

    float get_hitscan_threshold_m() const { return config_.hitscan_threshold_m; }
    void set_hitscan_threshold_m(float v) { config_.hitscan_threshold_m = v; }

    float get_penetration_power() const { return config_.penetration_power; }
    void set_penetration_power(float v) { config_.penetration_power = v; }

    int get_max_penetrations() const { return static_cast<int>(config_.max_penetrations); }
    void set_max_penetrations(int v) { config_.max_penetrations = static_cast<std::uint8_t>(v < 0 ? 0 : v); }

    float get_recoil_recovery_speed() const { return config_.recoil_recovery_speed; }
    void set_recoil_recovery_speed(float v) { config_.recoil_recovery_speed = v; }

    float evaluate_damage_dropoff(float distance_m) const { return config_.evaluate_damage_dropoff(distance_m); }
    godot::Vector2 get_recoil_pattern_kick(int shot_index) const {
        const Vec2 kick = config_.get_recoil_pattern_kick(static_cast<std::uint32_t>(shot_index < 0 ? 0 : shot_index));
        return {kick.x, kick.y};
    }

    float get_base_spread_rad() const { return config_.base_spread_rad; }
    void set_base_spread_rad(float v) { config_.base_spread_rad = v; }

    float get_ads_spread_rad() const { return config_.ads_spread_rad; }
    void set_ads_spread_rad(float v) { config_.ads_spread_rad = v; }

    float get_move_spread_penalty_rad() const { return config_.move_spread_penalty_rad; }
    void set_move_spread_penalty_rad(float v) { config_.move_spread_penalty_rad = v; }

    float get_crouch_spread_multiplier() const { return config_.crouch_spread_multiplier; }
    void set_crouch_spread_multiplier(float v) { config_.crouch_spread_multiplier = v; }

    float get_recoil_pitch_rad() const { return config_.recoil_pitch_rad; }
    void set_recoil_pitch_rad(float v) { config_.recoil_pitch_rad = v; }

    float get_recoil_yaw_rad() const { return config_.recoil_yaw_rad; }
    void set_recoil_yaw_rad(float v) { config_.recoil_yaw_rad = v; }

    float get_drag_coefficient() const { return config_.drag_coefficient; }
    void set_drag_coefficient(float v) { config_.drag_coefficient = v; }

    float get_gravity_scale() const { return config_.gravity_scale; }
    void set_gravity_scale(float v) { config_.gravity_scale = v; }

    float get_max_range_m() const { return config_.max_range_m; }
    void set_max_range_m(float v) { config_.max_range_m = v; }

    int get_magazine_size() const { return static_cast<int>(config_.magazine_size); }
    void set_magazine_size(int v) { config_.magazine_size = static_cast<std::uint32_t>(v < 1 ? 1 : v); }

    int get_min_fire_interval_ticks() const { return static_cast<int>(config_.min_fire_interval_ticks()); }
};

} // namespace eod
