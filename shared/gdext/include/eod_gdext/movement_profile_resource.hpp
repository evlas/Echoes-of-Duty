#pragma once

#include "eod/movement_profile.hpp"

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace eod {

class MovementProfile : public godot::Resource {
    GDCLASS(MovementProfile, godot::Resource)

private:
    MovementProfileData data_{MovementProfileData::make_tactical_default()};

protected:
    static void _bind_methods();

public:
    MovementProfile() = default;

    const MovementProfileData& to_config() const noexcept { return data_; }
    void from_config(const MovementProfileData& cfg) noexcept { data_ = cfg; }

    static godot::Ref<MovementProfile> create_tactical_default();

    float get_walk_speed() const { return data_.walk_speed; }
    void set_walk_speed(float v) { data_.walk_speed = v; }

    float get_sprint_speed() const { return data_.sprint_speed; }
    void set_sprint_speed(float v) { data_.sprint_speed = v; }

    float get_crouch_speed() const { return data_.crouch_speed; }
    void set_crouch_speed(float v) { data_.crouch_speed = v; }

    float get_tactical_walk_speed() const { return data_.tactical_walk_speed; }
    void set_tactical_walk_speed(float v) { data_.tactical_walk_speed = v; }

    float get_ads_speed_multiplier() const { return data_.ads_speed_multiplier; }
    void set_ads_speed_multiplier(float v) { data_.ads_speed_multiplier = v; }

    float get_ground_acceleration() const { return data_.ground_acceleration; }
    void set_ground_acceleration(float v) { data_.ground_acceleration = v; }

    float get_ground_deceleration() const { return data_.ground_deceleration; }
    void set_ground_deceleration(float v) { data_.ground_deceleration = v; }

    float get_air_acceleration() const { return data_.air_acceleration; }
    void set_air_acceleration(float v) { data_.air_acceleration = v; }

    float get_jump_velocity() const { return data_.jump_velocity; }
    void set_jump_velocity(float v) { data_.jump_velocity = v; }

    float get_gravity() const { return data_.gravity; }
    void set_gravity(float v) { data_.gravity = v; }

    float get_max_slope_degrees() const { return data_.max_slope_degrees; }
    void set_max_slope_degrees(float v) { data_.max_slope_degrees = v; }

    float get_capsule_radius() const { return data_.capsule_radius; }
    void set_capsule_radius(float v) { data_.capsule_radius = v; }

    float get_standing_height() const { return data_.standing_height; }
    void set_standing_height(float v) { data_.standing_height = v; }

    float get_crouching_height() const { return data_.crouching_height; }
    void set_crouching_height(float v) { data_.crouching_height = v; }

    float get_standing_eye_height() const { return data_.standing_eye_height; }
    void set_standing_eye_height(float v) { data_.standing_eye_height = v; }

    float get_crouching_eye_height() const { return data_.crouching_eye_height; }
    void set_crouching_eye_height(float v) { data_.crouching_eye_height = v; }

    float get_max_speed_tolerance() const { return data_.max_speed_tolerance; }
    void set_max_speed_tolerance(float v) { data_.max_speed_tolerance = v; }

    float get_position_reconciliation_tolerance() const { return data_.position_reconciliation_tolerance; }
    void set_position_reconciliation_tolerance(float v) { data_.position_reconciliation_tolerance = v; }

    float get_tactical_sprint_speed() const { return data_.tactical_sprint_speed; }
    void set_tactical_sprint_speed(float v) { data_.tactical_sprint_speed = v; }

    float get_tactical_sprint_duration() const { return data_.tactical_sprint_duration; }
    void set_tactical_sprint_duration(float v) { data_.tactical_sprint_duration = v; }

    float get_tactical_sprint_recharge_rate() const { return data_.tactical_sprint_recharge_rate; }
    void set_tactical_sprint_recharge_rate(float v) { data_.tactical_sprint_recharge_rate = v; }

    float get_air_strafe_max_speed() const { return data_.air_strafe_max_speed; }
    void set_air_strafe_max_speed(float v) { data_.air_strafe_max_speed = v; }

    float get_air_drag() const { return data_.air_drag; }
    void set_air_drag(float v) { data_.air_drag = v; }

    float get_coyote_time_sec() const { return data_.coyote_time_sec; }
    void set_coyote_time_sec(float v) { data_.coyote_time_sec = v; }

    float get_jump_buffer_sec() const { return data_.jump_buffer_sec; }
    void set_jump_buffer_sec(float v) { data_.jump_buffer_sec = v; }

    float get_slide_entry_min_speed() const { return data_.slide_entry_min_speed; }
    void set_slide_entry_min_speed(float v) { data_.slide_entry_min_speed = v; }

    float get_slide_initial_speed() const { return data_.slide_initial_speed; }
    void set_slide_initial_speed(float v) { data_.slide_initial_speed = v; }

    float get_slide_min_exit_speed() const { return data_.slide_min_exit_speed; }
    void set_slide_min_exit_speed(float v) { data_.slide_min_exit_speed = v; }

    float get_slide_duration_sec() const { return data_.slide_duration_sec; }
    void set_slide_duration_sec(float v) { data_.slide_duration_sec = v; }

    float get_slide_decay_exponent() const { return data_.slide_decay_exponent; }
    void set_slide_decay_exponent(float v) { data_.slide_decay_exponent = v; }

    float get_slide_steer_rate() const { return data_.slide_steer_rate; }
    void set_slide_steer_rate(float v) { data_.slide_steer_rate = v; }

    float get_slide_cooldown_sec() const { return data_.slide_cooldown_sec; }
    void set_slide_cooldown_sec(float v) { data_.slide_cooldown_sec = v; }

    float get_sliding_height() const { return data_.sliding_height; }
    void set_sliding_height(float v) { data_.sliding_height = v; }

    float get_sliding_eye_height() const { return data_.sliding_eye_height; }
    void set_sliding_eye_height(float v) { data_.sliding_eye_height = v; }

    float get_capsule_transition_speed() const { return data_.capsule_transition_speed; }
    void set_capsule_transition_speed(float v) { data_.capsule_transition_speed = v; }

    float get_ceiling_clearance_margin() const { return data_.ceiling_clearance_margin; }
    void set_ceiling_clearance_margin(float v) { data_.ceiling_clearance_margin = v; }

    float get_mantle_lower_ray_height() const { return data_.mantle_lower_ray_height; }
    void set_mantle_lower_ray_height(float v) { data_.mantle_lower_ray_height = v; }

    float get_mantle_upper_ray_height() const { return data_.mantle_upper_ray_height; }
    void set_mantle_upper_ray_height(float v) { data_.mantle_upper_ray_height = v; }

    float get_mantle_probe_distance() const { return data_.mantle_probe_distance; }
    void set_mantle_probe_distance(float v) { data_.mantle_probe_distance = v; }

    float get_mantle_min_height() const { return data_.mantle_min_height; }
    void set_mantle_min_height(float v) { data_.mantle_min_height = v; }

    float get_mantle_max_height() const { return data_.mantle_max_height; }
    void set_mantle_max_height(float v) { data_.mantle_max_height = v; }

    float get_mantle_duration_sec() const { return data_.mantle_duration_sec; }
    void set_mantle_duration_sec(float v) { data_.mantle_duration_sec = v; }

    float get_vault_duration_sec() const { return data_.vault_duration_sec; }
    void set_vault_duration_sec(float v) { data_.vault_duration_sec = v; }

    float get_mantle_forward_offset() const { return data_.mantle_forward_offset; }
    void set_mantle_forward_offset(float v) { data_.mantle_forward_offset = v; }

    float get_vault_forward_offset() const { return data_.vault_forward_offset; }
    void set_vault_forward_offset(float v) { data_.vault_forward_offset = v; }

    float get_mantle_max_approach_dot() const { return data_.mantle_max_approach_dot; }
    void set_mantle_max_approach_dot(float v) { data_.mantle_max_approach_dot = v; }
};

} // namespace eod
