#include "eod_gdext/weapon_data_resource.hpp"

namespace eod {

void WeaponData::_bind_methods() {
    godot::ClassDB::bind_static_method("WeaponData", godot::D_METHOD("create_preset", "preset_name"), &WeaponData::create_preset);

    godot::ClassDB::bind_method(godot::D_METHOD("get_weapon_id"), &WeaponData::get_weapon_id);
    godot::ClassDB::bind_method(godot::D_METHOD("set_weapon_id", "value"), &WeaponData::set_weapon_id);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::INT, "weapon_id"), "set_weapon_id", "get_weapon_id");

    godot::ClassDB::bind_method(godot::D_METHOD("get_fire_rate_rpm"), &WeaponData::get_fire_rate_rpm);
    godot::ClassDB::bind_method(godot::D_METHOD("set_fire_rate_rpm", "value"), &WeaponData::set_fire_rate_rpm);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "fire_rate_rpm"), "set_fire_rate_rpm", "get_fire_rate_rpm");

    godot::ClassDB::bind_method(godot::D_METHOD("get_muzzle_velocity"), &WeaponData::get_muzzle_velocity);
    godot::ClassDB::bind_method(godot::D_METHOD("set_muzzle_velocity", "value"), &WeaponData::set_muzzle_velocity);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "muzzle_velocity"), "set_muzzle_velocity", "get_muzzle_velocity");

    godot::ClassDB::bind_method(godot::D_METHOD("get_base_damage"), &WeaponData::get_base_damage);
    godot::ClassDB::bind_method(godot::D_METHOD("set_base_damage", "value"), &WeaponData::set_base_damage);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "base_damage"), "set_base_damage", "get_base_damage");

    godot::ClassDB::bind_method(godot::D_METHOD("get_min_damage_ratio"), &WeaponData::get_min_damage_ratio);
    godot::ClassDB::bind_method(godot::D_METHOD("set_min_damage_ratio", "value"), &WeaponData::set_min_damage_ratio);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "min_damage_ratio"), "set_min_damage_ratio", "get_min_damage_ratio");

    godot::ClassDB::bind_method(godot::D_METHOD("get_damage_falloff_start_m"), &WeaponData::get_damage_falloff_start_m);
    godot::ClassDB::bind_method(godot::D_METHOD("set_damage_falloff_start_m", "value"), &WeaponData::set_damage_falloff_start_m);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "damage_falloff_start_m"), "set_damage_falloff_start_m", "get_damage_falloff_start_m");

    godot::ClassDB::bind_method(godot::D_METHOD("get_damage_falloff_end_m"), &WeaponData::get_damage_falloff_end_m);
    godot::ClassDB::bind_method(godot::D_METHOD("set_damage_falloff_end_m", "value"), &WeaponData::set_damage_falloff_end_m);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "damage_falloff_end_m"), "set_damage_falloff_end_m", "get_damage_falloff_end_m");

    godot::ClassDB::bind_method(godot::D_METHOD("get_armor_penetration"), &WeaponData::get_armor_penetration);
    godot::ClassDB::bind_method(godot::D_METHOD("set_armor_penetration", "value"), &WeaponData::set_armor_penetration);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "armor_penetration"), "set_armor_penetration", "get_armor_penetration");

    godot::ClassDB::bind_method(godot::D_METHOD("get_headshot_multiplier"), &WeaponData::get_headshot_multiplier);
    godot::ClassDB::bind_method(godot::D_METHOD("set_headshot_multiplier", "value"), &WeaponData::set_headshot_multiplier);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "headshot_multiplier"), "set_headshot_multiplier", "get_headshot_multiplier");

    godot::ClassDB::bind_method(godot::D_METHOD("get_torso_multiplier"), &WeaponData::get_torso_multiplier);
    godot::ClassDB::bind_method(godot::D_METHOD("set_torso_multiplier", "value"), &WeaponData::set_torso_multiplier);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "torso_multiplier"), "set_torso_multiplier", "get_torso_multiplier");

    godot::ClassDB::bind_method(godot::D_METHOD("get_stomach_multiplier"), &WeaponData::get_stomach_multiplier);
    godot::ClassDB::bind_method(godot::D_METHOD("set_stomach_multiplier", "value"), &WeaponData::set_stomach_multiplier);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "stomach_multiplier"), "set_stomach_multiplier", "get_stomach_multiplier");

    godot::ClassDB::bind_method(godot::D_METHOD("get_arms_multiplier"), &WeaponData::get_arms_multiplier);
    godot::ClassDB::bind_method(godot::D_METHOD("set_arms_multiplier", "value"), &WeaponData::set_arms_multiplier);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "arms_multiplier"), "set_arms_multiplier", "get_arms_multiplier");

    godot::ClassDB::bind_method(godot::D_METHOD("get_legs_multiplier"), &WeaponData::get_legs_multiplier);
    godot::ClassDB::bind_method(godot::D_METHOD("set_legs_multiplier", "value"), &WeaponData::set_legs_multiplier);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "legs_multiplier"), "set_legs_multiplier", "get_legs_multiplier");

    godot::ClassDB::bind_method(godot::D_METHOD("get_damage_falloff_exponent"), &WeaponData::get_damage_falloff_exponent);
    godot::ClassDB::bind_method(godot::D_METHOD("set_damage_falloff_exponent", "value"), &WeaponData::set_damage_falloff_exponent);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "damage_falloff_exponent"), "set_damage_falloff_exponent", "get_damage_falloff_exponent");

    godot::ClassDB::bind_method(godot::D_METHOD("get_hitscan_threshold_m"), &WeaponData::get_hitscan_threshold_m);
    godot::ClassDB::bind_method(godot::D_METHOD("set_hitscan_threshold_m", "value"), &WeaponData::set_hitscan_threshold_m);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "hitscan_threshold_m"), "set_hitscan_threshold_m", "get_hitscan_threshold_m");

    godot::ClassDB::bind_method(godot::D_METHOD("get_penetration_power"), &WeaponData::get_penetration_power);
    godot::ClassDB::bind_method(godot::D_METHOD("set_penetration_power", "value"), &WeaponData::set_penetration_power);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "penetration_power"), "set_penetration_power", "get_penetration_power");

    godot::ClassDB::bind_method(godot::D_METHOD("get_max_penetrations"), &WeaponData::get_max_penetrations);
    godot::ClassDB::bind_method(godot::D_METHOD("set_max_penetrations", "value"), &WeaponData::set_max_penetrations);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::INT, "max_penetrations"), "set_max_penetrations", "get_max_penetrations");

    godot::ClassDB::bind_method(godot::D_METHOD("get_recoil_recovery_speed"), &WeaponData::get_recoil_recovery_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_recoil_recovery_speed", "value"), &WeaponData::set_recoil_recovery_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "recoil_recovery_speed"), "set_recoil_recovery_speed", "get_recoil_recovery_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("evaluate_damage_dropoff", "distance_m"), &WeaponData::evaluate_damage_dropoff);
    godot::ClassDB::bind_method(godot::D_METHOD("get_recoil_pattern_kick", "shot_index"), &WeaponData::get_recoil_pattern_kick);

    godot::ClassDB::bind_method(godot::D_METHOD("get_base_spread_rad"), &WeaponData::get_base_spread_rad);
    godot::ClassDB::bind_method(godot::D_METHOD("set_base_spread_rad", "value"), &WeaponData::set_base_spread_rad);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "base_spread_rad"), "set_base_spread_rad", "get_base_spread_rad");

    godot::ClassDB::bind_method(godot::D_METHOD("get_ads_spread_rad"), &WeaponData::get_ads_spread_rad);
    godot::ClassDB::bind_method(godot::D_METHOD("set_ads_spread_rad", "value"), &WeaponData::set_ads_spread_rad);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "ads_spread_rad"), "set_ads_spread_rad", "get_ads_spread_rad");

    godot::ClassDB::bind_method(godot::D_METHOD("get_move_spread_penalty_rad"), &WeaponData::get_move_spread_penalty_rad);
    godot::ClassDB::bind_method(godot::D_METHOD("set_move_spread_penalty_rad", "value"), &WeaponData::set_move_spread_penalty_rad);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "move_spread_penalty_rad"), "set_move_spread_penalty_rad", "get_move_spread_penalty_rad");

    godot::ClassDB::bind_method(godot::D_METHOD("get_crouch_spread_multiplier"), &WeaponData::get_crouch_spread_multiplier);
    godot::ClassDB::bind_method(godot::D_METHOD("set_crouch_spread_multiplier", "value"), &WeaponData::set_crouch_spread_multiplier);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "crouch_spread_multiplier"), "set_crouch_spread_multiplier", "get_crouch_spread_multiplier");

    godot::ClassDB::bind_method(godot::D_METHOD("get_recoil_pitch_rad"), &WeaponData::get_recoil_pitch_rad);
    godot::ClassDB::bind_method(godot::D_METHOD("set_recoil_pitch_rad", "value"), &WeaponData::set_recoil_pitch_rad);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "recoil_pitch_rad"), "set_recoil_pitch_rad", "get_recoil_pitch_rad");

    godot::ClassDB::bind_method(godot::D_METHOD("get_recoil_yaw_rad"), &WeaponData::get_recoil_yaw_rad);
    godot::ClassDB::bind_method(godot::D_METHOD("set_recoil_yaw_rad", "value"), &WeaponData::set_recoil_yaw_rad);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "recoil_yaw_rad"), "set_recoil_yaw_rad", "get_recoil_yaw_rad");

    godot::ClassDB::bind_method(godot::D_METHOD("get_drag_coefficient"), &WeaponData::get_drag_coefficient);
    godot::ClassDB::bind_method(godot::D_METHOD("set_drag_coefficient", "value"), &WeaponData::set_drag_coefficient);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "drag_coefficient"), "set_drag_coefficient", "get_drag_coefficient");

    godot::ClassDB::bind_method(godot::D_METHOD("get_gravity_scale"), &WeaponData::get_gravity_scale);
    godot::ClassDB::bind_method(godot::D_METHOD("set_gravity_scale", "value"), &WeaponData::set_gravity_scale);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "gravity_scale"), "set_gravity_scale", "get_gravity_scale");

    godot::ClassDB::bind_method(godot::D_METHOD("get_max_range_m"), &WeaponData::get_max_range_m);
    godot::ClassDB::bind_method(godot::D_METHOD("set_max_range_m", "value"), &WeaponData::set_max_range_m);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "max_range_m"), "set_max_range_m", "get_max_range_m");

    godot::ClassDB::bind_method(godot::D_METHOD("get_magazine_size"), &WeaponData::get_magazine_size);
    godot::ClassDB::bind_method(godot::D_METHOD("set_magazine_size", "value"), &WeaponData::set_magazine_size);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::INT, "magazine_size"), "set_magazine_size", "get_magazine_size");

    godot::ClassDB::bind_method(godot::D_METHOD("get_min_fire_interval_ticks"), &WeaponData::get_min_fire_interval_ticks);
}

godot::Ref<WeaponData> WeaponData::create_preset(const godot::String& preset_name) {
    godot::Ref<WeaponData> ref;
    ref.instantiate();
    const godot::String lower = preset_name.to_lower();
    if (lower == "smg") {
        ref->from_config(WeaponDataConfig::make_smg());
    } else if (lower == "marksman" || lower == "dmr") {
        ref->from_config(WeaponDataConfig::make_marksman_rifle());
    } else if (lower == "sidearm" || lower == "pistol") {
        ref->from_config(WeaponDataConfig::make_sidearm());
    } else {
        ref->from_config(WeaponDataConfig::make_assault_rifle());
    }
    return ref;
}

} // namespace eod
