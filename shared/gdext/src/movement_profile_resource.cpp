#include "eod_gdext/movement_profile_resource.hpp"

namespace eod {

void MovementProfile::_bind_methods() {
    godot::ClassDB::bind_static_method("MovementProfile", godot::D_METHOD("create_tactical_default"), &MovementProfile::create_tactical_default);

    godot::ClassDB::bind_method(godot::D_METHOD("get_walk_speed"), &MovementProfile::get_walk_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_walk_speed", "value"), &MovementProfile::set_walk_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "walk_speed"), "set_walk_speed", "get_walk_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_sprint_speed"), &MovementProfile::get_sprint_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_sprint_speed", "value"), &MovementProfile::set_sprint_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "sprint_speed"), "set_sprint_speed", "get_sprint_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_crouch_speed"), &MovementProfile::get_crouch_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_crouch_speed", "value"), &MovementProfile::set_crouch_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "crouch_speed"), "set_crouch_speed", "get_crouch_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_tactical_walk_speed"), &MovementProfile::get_tactical_walk_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_tactical_walk_speed", "value"), &MovementProfile::set_tactical_walk_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "tactical_walk_speed"), "set_tactical_walk_speed", "get_tactical_walk_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_ads_speed_multiplier"), &MovementProfile::get_ads_speed_multiplier);
    godot::ClassDB::bind_method(godot::D_METHOD("set_ads_speed_multiplier", "value"), &MovementProfile::set_ads_speed_multiplier);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "ads_speed_multiplier"), "set_ads_speed_multiplier", "get_ads_speed_multiplier");

    godot::ClassDB::bind_method(godot::D_METHOD("get_ground_acceleration"), &MovementProfile::get_ground_acceleration);
    godot::ClassDB::bind_method(godot::D_METHOD("set_ground_acceleration", "value"), &MovementProfile::set_ground_acceleration);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "ground_acceleration"), "set_ground_acceleration", "get_ground_acceleration");

    godot::ClassDB::bind_method(godot::D_METHOD("get_ground_deceleration"), &MovementProfile::get_ground_deceleration);
    godot::ClassDB::bind_method(godot::D_METHOD("set_ground_deceleration", "value"), &MovementProfile::set_ground_deceleration);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "ground_deceleration"), "set_ground_deceleration", "get_ground_deceleration");

    godot::ClassDB::bind_method(godot::D_METHOD("get_air_acceleration"), &MovementProfile::get_air_acceleration);
    godot::ClassDB::bind_method(godot::D_METHOD("set_air_acceleration", "value"), &MovementProfile::set_air_acceleration);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "air_acceleration"), "set_air_acceleration", "get_air_acceleration");

    godot::ClassDB::bind_method(godot::D_METHOD("get_jump_velocity"), &MovementProfile::get_jump_velocity);
    godot::ClassDB::bind_method(godot::D_METHOD("set_jump_velocity", "value"), &MovementProfile::set_jump_velocity);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "jump_velocity"), "set_jump_velocity", "get_jump_velocity");

    godot::ClassDB::bind_method(godot::D_METHOD("get_gravity"), &MovementProfile::get_gravity);
    godot::ClassDB::bind_method(godot::D_METHOD("set_gravity", "value"), &MovementProfile::set_gravity);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "gravity"), "set_gravity", "get_gravity");

    godot::ClassDB::bind_method(godot::D_METHOD("get_max_slope_degrees"), &MovementProfile::get_max_slope_degrees);
    godot::ClassDB::bind_method(godot::D_METHOD("set_max_slope_degrees", "value"), &MovementProfile::set_max_slope_degrees);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "max_slope_degrees"), "set_max_slope_degrees", "get_max_slope_degrees");

    godot::ClassDB::bind_method(godot::D_METHOD("get_capsule_radius"), &MovementProfile::get_capsule_radius);
    godot::ClassDB::bind_method(godot::D_METHOD("set_capsule_radius", "value"), &MovementProfile::set_capsule_radius);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "capsule_radius"), "set_capsule_radius", "get_capsule_radius");

    godot::ClassDB::bind_method(godot::D_METHOD("get_standing_height"), &MovementProfile::get_standing_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_standing_height", "value"), &MovementProfile::set_standing_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "standing_height"), "set_standing_height", "get_standing_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_crouching_height"), &MovementProfile::get_crouching_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_crouching_height", "value"), &MovementProfile::set_crouching_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "crouching_height"), "set_crouching_height", "get_crouching_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_standing_eye_height"), &MovementProfile::get_standing_eye_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_standing_eye_height", "value"), &MovementProfile::set_standing_eye_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "standing_eye_height"), "set_standing_eye_height", "get_standing_eye_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_crouching_eye_height"), &MovementProfile::get_crouching_eye_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_crouching_eye_height", "value"), &MovementProfile::set_crouching_eye_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "crouching_eye_height"), "set_crouching_eye_height", "get_crouching_eye_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_max_speed_tolerance"), &MovementProfile::get_max_speed_tolerance);
    godot::ClassDB::bind_method(godot::D_METHOD("set_max_speed_tolerance", "value"), &MovementProfile::set_max_speed_tolerance);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "max_speed_tolerance"), "set_max_speed_tolerance", "get_max_speed_tolerance");

    godot::ClassDB::bind_method(godot::D_METHOD("get_position_reconciliation_tolerance"), &MovementProfile::get_position_reconciliation_tolerance);
    godot::ClassDB::bind_method(godot::D_METHOD("set_position_reconciliation_tolerance", "value"), &MovementProfile::set_position_reconciliation_tolerance);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "position_reconciliation_tolerance"), "set_position_reconciliation_tolerance", "get_position_reconciliation_tolerance");

    godot::ClassDB::bind_method(godot::D_METHOD("get_tactical_sprint_speed"), &MovementProfile::get_tactical_sprint_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_tactical_sprint_speed", "value"), &MovementProfile::set_tactical_sprint_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "tactical_sprint_speed"), "set_tactical_sprint_speed", "get_tactical_sprint_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_tactical_sprint_duration"), &MovementProfile::get_tactical_sprint_duration);
    godot::ClassDB::bind_method(godot::D_METHOD("set_tactical_sprint_duration", "value"), &MovementProfile::set_tactical_sprint_duration);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "tactical_sprint_duration"), "set_tactical_sprint_duration", "get_tactical_sprint_duration");

    godot::ClassDB::bind_method(godot::D_METHOD("get_tactical_sprint_recharge_rate"), &MovementProfile::get_tactical_sprint_recharge_rate);
    godot::ClassDB::bind_method(godot::D_METHOD("set_tactical_sprint_recharge_rate", "value"), &MovementProfile::set_tactical_sprint_recharge_rate);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "tactical_sprint_recharge_rate"), "set_tactical_sprint_recharge_rate", "get_tactical_sprint_recharge_rate");

    godot::ClassDB::bind_method(godot::D_METHOD("get_air_strafe_max_speed"), &MovementProfile::get_air_strafe_max_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_air_strafe_max_speed", "value"), &MovementProfile::set_air_strafe_max_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "air_strafe_max_speed"), "set_air_strafe_max_speed", "get_air_strafe_max_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_air_drag"), &MovementProfile::get_air_drag);
    godot::ClassDB::bind_method(godot::D_METHOD("set_air_drag", "value"), &MovementProfile::set_air_drag);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "air_drag"), "set_air_drag", "get_air_drag");

    godot::ClassDB::bind_method(godot::D_METHOD("get_coyote_time_sec"), &MovementProfile::get_coyote_time_sec);
    godot::ClassDB::bind_method(godot::D_METHOD("set_coyote_time_sec", "value"), &MovementProfile::set_coyote_time_sec);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "coyote_time_sec"), "set_coyote_time_sec", "get_coyote_time_sec");

    godot::ClassDB::bind_method(godot::D_METHOD("get_jump_buffer_sec"), &MovementProfile::get_jump_buffer_sec);
    godot::ClassDB::bind_method(godot::D_METHOD("set_jump_buffer_sec", "value"), &MovementProfile::set_jump_buffer_sec);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "jump_buffer_sec"), "set_jump_buffer_sec", "get_jump_buffer_sec");

    godot::ClassDB::bind_method(godot::D_METHOD("get_slide_entry_min_speed"), &MovementProfile::get_slide_entry_min_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_slide_entry_min_speed", "value"), &MovementProfile::set_slide_entry_min_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "slide_entry_min_speed"), "set_slide_entry_min_speed", "get_slide_entry_min_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_slide_initial_speed"), &MovementProfile::get_slide_initial_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_slide_initial_speed", "value"), &MovementProfile::set_slide_initial_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "slide_initial_speed"), "set_slide_initial_speed", "get_slide_initial_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_slide_min_exit_speed"), &MovementProfile::get_slide_min_exit_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_slide_min_exit_speed", "value"), &MovementProfile::set_slide_min_exit_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "slide_min_exit_speed"), "set_slide_min_exit_speed", "get_slide_min_exit_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_slide_duration_sec"), &MovementProfile::get_slide_duration_sec);
    godot::ClassDB::bind_method(godot::D_METHOD("set_slide_duration_sec", "value"), &MovementProfile::set_slide_duration_sec);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "slide_duration_sec"), "set_slide_duration_sec", "get_slide_duration_sec");

    godot::ClassDB::bind_method(godot::D_METHOD("get_slide_decay_exponent"), &MovementProfile::get_slide_decay_exponent);
    godot::ClassDB::bind_method(godot::D_METHOD("set_slide_decay_exponent", "value"), &MovementProfile::set_slide_decay_exponent);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "slide_decay_exponent"), "set_slide_decay_exponent", "get_slide_decay_exponent");

    godot::ClassDB::bind_method(godot::D_METHOD("get_slide_steer_rate"), &MovementProfile::get_slide_steer_rate);
    godot::ClassDB::bind_method(godot::D_METHOD("set_slide_steer_rate", "value"), &MovementProfile::set_slide_steer_rate);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "slide_steer_rate"), "set_slide_steer_rate", "get_slide_steer_rate");

    godot::ClassDB::bind_method(godot::D_METHOD("get_slide_cooldown_sec"), &MovementProfile::get_slide_cooldown_sec);
    godot::ClassDB::bind_method(godot::D_METHOD("set_slide_cooldown_sec", "value"), &MovementProfile::set_slide_cooldown_sec);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "slide_cooldown_sec"), "set_slide_cooldown_sec", "get_slide_cooldown_sec");

    godot::ClassDB::bind_method(godot::D_METHOD("get_sliding_height"), &MovementProfile::get_sliding_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_sliding_height", "value"), &MovementProfile::set_sliding_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "sliding_height"), "set_sliding_height", "get_sliding_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_sliding_eye_height"), &MovementProfile::get_sliding_eye_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_sliding_eye_height", "value"), &MovementProfile::set_sliding_eye_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "sliding_eye_height"), "set_sliding_eye_height", "get_sliding_eye_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_capsule_transition_speed"), &MovementProfile::get_capsule_transition_speed);
    godot::ClassDB::bind_method(godot::D_METHOD("set_capsule_transition_speed", "value"), &MovementProfile::set_capsule_transition_speed);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "capsule_transition_speed"), "set_capsule_transition_speed", "get_capsule_transition_speed");

    godot::ClassDB::bind_method(godot::D_METHOD("get_ceiling_clearance_margin"), &MovementProfile::get_ceiling_clearance_margin);
    godot::ClassDB::bind_method(godot::D_METHOD("set_ceiling_clearance_margin", "value"), &MovementProfile::set_ceiling_clearance_margin);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "ceiling_clearance_margin"), "set_ceiling_clearance_margin", "get_ceiling_clearance_margin");

    godot::ClassDB::bind_method(godot::D_METHOD("get_mantle_lower_ray_height"), &MovementProfile::get_mantle_lower_ray_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_mantle_lower_ray_height", "value"), &MovementProfile::set_mantle_lower_ray_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "mantle_lower_ray_height"), "set_mantle_lower_ray_height", "get_mantle_lower_ray_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_mantle_upper_ray_height"), &MovementProfile::get_mantle_upper_ray_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_mantle_upper_ray_height", "value"), &MovementProfile::set_mantle_upper_ray_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "mantle_upper_ray_height"), "set_mantle_upper_ray_height", "get_mantle_upper_ray_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_mantle_probe_distance"), &MovementProfile::get_mantle_probe_distance);
    godot::ClassDB::bind_method(godot::D_METHOD("set_mantle_probe_distance", "value"), &MovementProfile::set_mantle_probe_distance);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "mantle_probe_distance"), "set_mantle_probe_distance", "get_mantle_probe_distance");

    godot::ClassDB::bind_method(godot::D_METHOD("get_mantle_min_height"), &MovementProfile::get_mantle_min_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_mantle_min_height", "value"), &MovementProfile::set_mantle_min_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "mantle_min_height"), "set_mantle_min_height", "get_mantle_min_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_mantle_max_height"), &MovementProfile::get_mantle_max_height);
    godot::ClassDB::bind_method(godot::D_METHOD("set_mantle_max_height", "value"), &MovementProfile::set_mantle_max_height);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "mantle_max_height"), "set_mantle_max_height", "get_mantle_max_height");

    godot::ClassDB::bind_method(godot::D_METHOD("get_mantle_duration_sec"), &MovementProfile::get_mantle_duration_sec);
    godot::ClassDB::bind_method(godot::D_METHOD("set_mantle_duration_sec", "value"), &MovementProfile::set_mantle_duration_sec);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "mantle_duration_sec"), "set_mantle_duration_sec", "get_mantle_duration_sec");

    godot::ClassDB::bind_method(godot::D_METHOD("get_vault_duration_sec"), &MovementProfile::get_vault_duration_sec);
    godot::ClassDB::bind_method(godot::D_METHOD("set_vault_duration_sec", "value"), &MovementProfile::set_vault_duration_sec);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "vault_duration_sec"), "set_vault_duration_sec", "get_vault_duration_sec");

    godot::ClassDB::bind_method(godot::D_METHOD("get_mantle_forward_offset"), &MovementProfile::get_mantle_forward_offset);
    godot::ClassDB::bind_method(godot::D_METHOD("set_mantle_forward_offset", "value"), &MovementProfile::set_mantle_forward_offset);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "mantle_forward_offset"), "set_mantle_forward_offset", "get_mantle_forward_offset");

    godot::ClassDB::bind_method(godot::D_METHOD("get_vault_forward_offset"), &MovementProfile::get_vault_forward_offset);
    godot::ClassDB::bind_method(godot::D_METHOD("set_vault_forward_offset", "value"), &MovementProfile::set_vault_forward_offset);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "vault_forward_offset"), "set_vault_forward_offset", "get_vault_forward_offset");

    godot::ClassDB::bind_method(godot::D_METHOD("get_mantle_max_approach_dot"), &MovementProfile::get_mantle_max_approach_dot);
    godot::ClassDB::bind_method(godot::D_METHOD("set_mantle_max_approach_dot", "value"), &MovementProfile::set_mantle_max_approach_dot);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "mantle_max_approach_dot"), "set_mantle_max_approach_dot", "get_mantle_max_approach_dot");
}

godot::Ref<MovementProfile> MovementProfile::create_tactical_default() {
    godot::Ref<MovementProfile> ref;
    ref.instantiate();
    ref->from_config(MovementProfileData::make_tactical_default());
    return ref;
}

} // namespace eod
