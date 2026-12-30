#pragma once

#include "eod_gdext/movement_profile_resource.hpp"
#include "eod_gdext/weapon_data_resource.hpp"

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace eod {

class EodDeterministicValidator : public godot::RefCounted {
  GDCLASS(EodDeterministicValidator, godot::RefCounted)

protected:
  static void _bind_methods();

public:
  static godot::Dictionary
  simulate_movement(const godot::Dictionary &current_state,
                    const godot::Dictionary &input_frame,
                    const godot::Ref<MovementProfile> &profile,
                    bool is_grounded, float floor_y = 0.0f);

  static godot::Dictionary
  validate_movement(const godot::Dictionary &prev_state,
                    const godot::Dictionary &claimed_next_state,
                    const godot::Dictionary &input_frame,
                    const godot::Ref<MovementProfile> &profile,
                    bool was_grounded, float floor_y = 0.0f);

    static godot::Dictionary create_character_state_gd(
        const godot::Vector3& spawn_pos,
        const godot::Ref<MovementProfile>& profile
    );

    static godot::Dictionary step_character_gd(
        const godot::Dictionary& current_state,
        const godot::Dictionary& input_frame,
        const godot::Dictionary& env_query,
        const godot::Ref<MovementProfile>& profile
    );

    static godot::Dictionary validate_character_step_gd(
        const godot::Dictionary& prev_state,
        const godot::Dictionary& claimed_next_snapshot,
        const godot::Dictionary& input_frame,
        const godot::Dictionary& env_query,
        const godot::Ref<MovementProfile>& profile
    );

  static godot::Dictionary
  simulate_ballistic_step_gd(const godot::Vector3 &position,
                             const godot::Vector3 &velocity,
                             float distance_traveled_m, float age_seconds,
                             const godot::Ref<WeaponData> &weapon, float dt);

  static godot::Dictionary
  validate_fire_event_gd(const godot::Dictionary &fire_packet,
                         const godot::Dictionary &shooter_state,
                         int last_fire_tick, bool has_fired_before,
                         const godot::Ref<WeaponData> &weapon,
                         const godot::Ref<MovementProfile> &profile);

  static godot::Dictionary resolve_shot_gd(
      const godot::Dictionary &fire_packet,
      const godot::Dictionary &shooter_state, std::int64_t last_fire_tick,
      bool has_fired_before, const godot::Ref<WeaponData> &weapon,
      const godot::Ref<MovementProfile> &profile, std::int64_t target_id,
      const godot::Dictionary &target_state, float target_yaw_rad);

  static godot::Dictionary validate_ballistic_trajectory_gd(
      const godot::Dictionary &fire_packet,
      const godot::Dictionary &shooter_state, std::int64_t last_fire_tick,
      bool has_fired_before, const godot::Ref<WeaponData> &weapon,
      const godot::Ref<MovementProfile> &profile,
      const godot::Vector3 &claimed_hit_point, float max_hit_error_m = 0.25f);

  static godot::Dictionary evaluate_penetration_gd(
      const godot::String &material_name, float thickness_m,
      float penetration_power, float damage_ratio);

  static godot::Dictionary compute_hybrid_damage_gd(
      const godot::Ref<WeaponData> &weapon, int hitbox_zone,
      float total_distance_m, float wallbang_damage_ratio, float current_hp,
      float current_armor);

  static godot::Array get_stance_hitbox_definitions_gd(int stance);

  static godot::Dictionary compute_ragdoll_impulse_gd(
      int hitbox_zone, const godot::Vector3 &hit_pos,
      const godot::Vector3 &hit_direction, float damage_applied,
      bool is_headshot);

  static godot::PackedByteArray
  encode_input_frame(const godot::Dictionary &input_frame);
  static godot::Dictionary
  decode_input_frame(const godot::PackedByteArray &bytes);

  static godot::PackedByteArray
  encode_player_snapshot(const godot::Dictionary &snapshot);
  static godot::Dictionary
  decode_player_snapshot(const godot::PackedByteArray &bytes);

  static godot::PackedByteArray
  encode_fire_event(const godot::Dictionary &packet);
  static godot::Dictionary
  decode_fire_event(const godot::PackedByteArray &bytes);

  static godot::PackedByteArray
  encode_hit_confirm(const godot::Dictionary &packet);
  static godot::Dictionary
  decode_hit_confirm(const godot::PackedByteArray &bytes);

  static godot::PackedByteArray
  encode_map_handshake(const godot::Dictionary &packet);
  static godot::Dictionary
  decode_map_handshake(const godot::PackedByteArray &bytes);

  static godot::Dictionary
  validate_map_handshake_gd(const godot::Dictionary &client_pkt,
                            const godot::String &server_map_name,
                            const godot::String &server_checksum_hex,
                            int server_map_version);

  static godot::PackedByteArray
  encode_synthetic_entity_state(const godot::Dictionary &state);
  static godot::Dictionary
  decode_synthetic_entity_state(const godot::PackedByteArray &bytes);

  static godot::Dictionary
  apply_gunsmith_loadout_gd(const godot::Ref<WeaponData> &weapon,
                            const godot::Dictionary &loadout);
};

} // namespace eod
