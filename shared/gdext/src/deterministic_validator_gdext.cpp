#include "eod_gdext/deterministic_validator_gdext.hpp"

#include "eod/ballistics.hpp"
#include "eod/character_controller.hpp"
#include "eod/deterministic_sim.hpp"
#include "eod/gunsmith.hpp"

#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <cstring>

namespace eod {

namespace {

inline Vec2 to_eod_v2(const godot::Vector2& v) noexcept { return {v.x, v.y}; }
inline Vec3 to_eod_v3(const godot::Vector3& v) noexcept { return {v.x, v.y, v.z}; }
inline godot::Vector2 to_gd_v2(const Vec2& v) noexcept { return {v.x, v.y}; }
inline godot::Vector3 to_gd_v3(const Vec3& v) noexcept { return {v.x, v.y, v.z}; }

inline std::uint32_t variant_to_u32(const godot::Variant& v) noexcept {
    const std::int64_t raw = static_cast<std::int64_t>(v);
    return raw < 0 ? 0u : static_cast<std::uint32_t>(raw);
}

InputFrame dict_to_input(const godot::Dictionary& d) {
    InputFrame frame{};
    frame.sequence_id = variant_to_u32(d.get("sequence_id", static_cast<std::int64_t>(0)));
    frame.delta = float(d.get("delta", kFixedDelta));
    frame.move_axis = to_eod_v2(godot::Vector2(d.get("move_axis", godot::Vector2())));
    frame.yaw = float(d.get("yaw", 0.0f));
    frame.pitch = float(d.get("pitch", 0.0f));
    frame.buttons = variant_to_u32(d.get("buttons", static_cast<std::int64_t>(0)));
    return frame;
}

godot::Dictionary input_to_dict(const InputFrame& f) {
    godot::Dictionary d;
    d["sequence_id"] = static_cast<std::int64_t>(f.sequence_id);
    d["delta"] = f.delta;
    d["move_axis"] = to_gd_v2(f.move_axis);
    d["yaw"] = f.yaw;
    d["pitch"] = f.pitch;
    d["buttons"] = static_cast<std::int64_t>(f.buttons);
    return d;
}

PlayerStateSnapshot dict_to_snapshot(const godot::Dictionary& d) {
    PlayerStateSnapshot s{};
    s.tick = variant_to_u32(d.get("tick", static_cast<std::int64_t>(0)));
    s.position = to_eod_v3(godot::Vector3(d.get("position", godot::Vector3())));
    s.velocity = to_eod_v3(godot::Vector3(d.get("velocity", godot::Vector3())));
    s.stance = static_cast<PlayerStance>(static_cast<std::int64_t>(d.get("stance", 0)));
    s.flags = static_cast<std::uint8_t>(static_cast<std::int64_t>(d.get("flags", PlayerStateFlag::kGrounded | PlayerStateFlag::kAlive)));
    s.hp = float(d.get("hp", 100.0f));
    s.armor = float(d.get("armor", 100.0f));
    return s;
}

godot::Dictionary snapshot_to_dict(const PlayerStateSnapshot& s) {
    godot::Dictionary d;
    d["tick"] = static_cast<std::int64_t>(s.tick);
    d["position"] = to_gd_v3(s.position);
    d["velocity"] = to_gd_v3(s.velocity);
    d["stance"] = static_cast<int>(s.stance);
    d["flags"] = static_cast<int>(s.flags);
    d["hp"] = s.hp;
    d["armor"] = s.armor;
    return d;
}

FireEventPacket dict_to_fire(const godot::Dictionary& d) {
    FireEventPacket p{};
    p.tick = variant_to_u32(d.get("tick", static_cast<std::int64_t>(0)));
    p.sequence_id = variant_to_u32(d.get("sequence_id", static_cast<std::int64_t>(0)));
    p.shooter_id = variant_to_u32(d.get("shooter_id", static_cast<std::int64_t>(0)));
    p.weapon_id = static_cast<std::uint16_t>(variant_to_u32(d.get("weapon_id", static_cast<std::int64_t>(1))));
    p.pellet_index = static_cast<std::uint16_t>(variant_to_u32(d.get("pellet_index", static_cast<std::int64_t>(0))));
    p.muzzle_origin = to_eod_v3(godot::Vector3(d.get("muzzle_origin", godot::Vector3())));
    p.aim_direction = to_eod_v3(godot::Vector3(d.get("aim_direction", godot::Vector3(0.0f, 0.0f, -1.0f))));
    p.spread_seed = variant_to_u32(d.get("spread_seed", static_cast<std::int64_t>(0)));
    return p;
}

godot::Dictionary fire_to_dict(const FireEventPacket& p) {
    godot::Dictionary d;
    d["tick"] = static_cast<std::int64_t>(p.tick);
    d["sequence_id"] = static_cast<std::int64_t>(p.sequence_id);
    d["shooter_id"] = static_cast<std::int64_t>(p.shooter_id);
    d["weapon_id"] = static_cast<int>(p.weapon_id);
    d["pellet_index"] = static_cast<int>(p.pellet_index);
    d["muzzle_origin"] = to_gd_v3(p.muzzle_origin);
    d["aim_direction"] = to_gd_v3(p.aim_direction);
    d["spread_seed"] = static_cast<std::int64_t>(p.spread_seed);
    return d;
}

HitConfirmPacket dict_to_hit(const godot::Dictionary& d) {
    HitConfirmPacket p{};
    p.tick = variant_to_u32(d.get("tick", static_cast<std::int64_t>(0)));
    p.shooter_id = variant_to_u32(d.get("shooter_id", static_cast<std::int64_t>(0)));
    p.target_id = variant_to_u32(d.get("target_id", static_cast<std::int64_t>(0)));
    p.weapon_id = static_cast<std::uint16_t>(variant_to_u32(d.get("weapon_id", static_cast<std::int64_t>(1))));
    p.hitbox_zone = static_cast<std::uint8_t>(static_cast<std::int64_t>(d.get("hitbox_zone", 0)));
    p.hit_flags = static_cast<std::uint8_t>(static_cast<std::int64_t>(d.get("hit_flags", 0)));
    p.damage_applied = float(d.get("damage_applied", 0.0f));
    p.remaining_hp = float(d.get("remaining_hp", 0.0f));
    p.remaining_armor = float(d.get("remaining_armor", 0.0f));
    p.hit_position = to_eod_v3(godot::Vector3(d.get("hit_position", godot::Vector3())));
    p.hit_direction = to_eod_v3(godot::Vector3(d.get("hit_direction", godot::Vector3(0.0f, 0.0f, -1.0f))));
    return p;
}

godot::Dictionary hit_to_dict(const HitConfirmPacket& p) {
    godot::Dictionary d;
    d["tick"] = static_cast<std::int64_t>(p.tick);
    d["shooter_id"] = static_cast<std::int64_t>(p.shooter_id);
    d["target_id"] = static_cast<std::int64_t>(p.target_id);
    d["weapon_id"] = static_cast<int>(p.weapon_id);
    d["hitbox_zone"] = static_cast<int>(p.hitbox_zone);
    d["hit_flags"] = static_cast<int>(p.hit_flags);
    d["damage_applied"] = p.damage_applied;
    d["remaining_hp"] = p.remaining_hp;
    d["remaining_armor"] = p.remaining_armor;
    d["hit_position"] = to_gd_v3(p.hit_position);
    d["hit_direction"] = to_gd_v3(p.hit_direction);
    return d;
}

template <std::size_t N>
godot::PackedByteArray array_to_packed(const std::array<std::uint8_t, N>& arr) {
    godot::PackedByteArray out;
    out.resize(static_cast<int64_t>(N));
    std::memcpy(out.ptrw(), arr.data(), N);
    return out;
}

CharacterEnvQuery dict_to_env(const godot::Dictionary& d) {
    CharacterEnvQuery e{};
    e.is_grounded = bool(d.get("is_grounded", true));
    e.floor_normal = to_eod_v3(godot::Vector3(d.get("floor_normal", godot::Vector3(0.0f, 1.0f, 0.0f))));
    e.floor_y = float(d.get("floor_y", 0.0f));
    e.use_external_collision = bool(d.get("use_external_collision", false));
    e.ceiling_blocked = bool(d.get("ceiling_blocked", false));
    e.max_available_height = float(d.get("max_available_height", 1.80f));
    e.lower_ray_hit = bool(d.get("lower_ray_hit", false));
    e.lower_ray_point = to_eod_v3(godot::Vector3(d.get("lower_ray_point", godot::Vector3())));
    e.lower_ray_normal = to_eod_v3(godot::Vector3(d.get("lower_ray_normal", godot::Vector3(0.0f, 0.0f, 1.0f))));
    e.upper_ray_hit = bool(d.get("upper_ray_hit", false));
    e.has_ledge_top = bool(d.get("has_ledge_top", false));
    e.ledge_top_y = float(d.get("ledge_top_y", 0.0f));
    e.ledge_is_thin_vault = bool(d.get("ledge_is_thin_vault", false));
    return e;
}

CharacterKinematicsState dict_to_char_state(const godot::Dictionary& d) {
    CharacterKinematicsState s{};
    if (d.has("snapshot")) {
        s.snapshot = dict_to_snapshot(godot::Dictionary(d["snapshot"]));
    }
    s.movement_state = static_cast<MovementState>(static_cast<std::int64_t>(d.get("movement_state", 0)));
    s.current_capsule_height = float(d.get("current_capsule_height", 1.80f));
    s.current_eye_height = float(d.get("current_eye_height", 1.62f));
    s.coyote_timer = float(d.get("coyote_timer", 0.0f));
    s.jump_buffer_timer = float(d.get("jump_buffer_timer", 0.0f));
    s.tactical_sprint_stamina = float(d.get("tactical_sprint_stamina", 3.5f));
    s.slide_timer = float(d.get("slide_timer", 0.0f));
    s.slide_cooldown_timer = float(d.get("slide_cooldown_timer", 0.0f));
    s.slide_direction = to_eod_v3(godot::Vector3(d.get("slide_direction", godot::Vector3(0.0f, 0.0f, -1.0f))));
    s.slide_entry_speed = float(d.get("slide_entry_speed", 0.0f));
    s.mantle_timer = float(d.get("mantle_timer", 0.0f));
    s.mantle_duration = float(d.get("mantle_duration", 0.0f));
    s.mantle_start_pos = to_eod_v3(godot::Vector3(d.get("mantle_start_pos", godot::Vector3())));
    s.mantle_target_pos = to_eod_v3(godot::Vector3(d.get("mantle_target_pos", godot::Vector3())));
    s.prev_jump_pressed = bool(d.get("prev_jump_pressed", false));
    s.prev_crouch_pressed = bool(d.get("prev_crouch_pressed", false));
    s.was_grounded = bool(d.get("was_grounded", true));
    return s;
}

godot::Dictionary char_state_to_dict(const CharacterKinematicsState& s) {
    godot::Dictionary d;
    d["snapshot"] = snapshot_to_dict(s.snapshot);
    d["movement_state"] = static_cast<int>(s.movement_state);
    d["current_capsule_height"] = s.current_capsule_height;
    d["current_eye_height"] = s.current_eye_height;
    d["coyote_timer"] = s.coyote_timer;
    d["jump_buffer_timer"] = s.jump_buffer_timer;
    d["tactical_sprint_stamina"] = s.tactical_sprint_stamina;
    d["slide_timer"] = s.slide_timer;
    d["slide_cooldown_timer"] = s.slide_cooldown_timer;
    d["slide_direction"] = to_gd_v3(s.slide_direction);
    d["slide_entry_speed"] = s.slide_entry_speed;
    d["mantle_timer"] = s.mantle_timer;
    d["mantle_duration"] = s.mantle_duration;
    d["mantle_start_pos"] = to_gd_v3(s.mantle_start_pos);
    d["mantle_target_pos"] = to_gd_v3(s.mantle_target_pos);
    d["prev_jump_pressed"] = s.prev_jump_pressed;
    d["prev_crouch_pressed"] = s.prev_crouch_pressed;
    d["was_grounded"] = s.was_grounded;
    return d;
}

godot::Dictionary char_events_to_dict(const CharacterStepEvents& ev) {
    godot::Dictionary d;
    d["state_changed"] = ev.state_changed;
    d["previous_state"] = static_cast<int>(ev.previous_state);
    d["new_state"] = static_cast<int>(ev.new_state);
    d["landed"] = ev.landed;
    d["landing_impact_speed"] = ev.landing_impact_speed;
    d["slide_started"] = ev.slide_started;
    d["slide_direction"] = to_gd_v3(ev.slide_direction);
    d["slide_initial_speed"] = ev.slide_initial_speed;
    d["mantle_started"] = ev.mantle_started;
    d["jumped"] = ev.jumped;
    return d;
}

} // namespace

void EodDeterministicValidator::_bind_methods() {
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("simulate_movement", "current_state", "input_frame", "profile", "is_grounded", "floor_y"),
        &EodDeterministicValidator::simulate_movement,
        DEFVAL(0.0f)
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("validate_movement", "prev_state", "claimed_next_state", "input_frame", "profile", "was_grounded", "floor_y"),
        &EodDeterministicValidator::validate_movement,
        DEFVAL(0.0f)
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("create_character_state", "spawn_pos", "profile"),
        &EodDeterministicValidator::create_character_state_gd
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("step_character", "current_state", "input_frame", "env_query", "profile"),
        &EodDeterministicValidator::step_character_gd
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("validate_character_step", "prev_state", "claimed_next_snapshot", "input_frame", "env_query", "profile"),
        &EodDeterministicValidator::validate_character_step_gd
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("simulate_ballistic_step", "position", "velocity", "distance_traveled_m", "age_seconds", "weapon", "dt"),
        &EodDeterministicValidator::simulate_ballistic_step_gd,
        DEFVAL(kFixedDelta)
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("validate_fire_event", "fire_packet", "shooter_state", "last_fire_tick", "has_fired_before", "weapon", "profile"),
        &EodDeterministicValidator::validate_fire_event_gd
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("resolve_shot", "fire_packet", "shooter_state", "last_fire_tick", "has_fired_before", "weapon", "profile", "target_id", "target_state", "target_yaw_rad"),
        &EodDeterministicValidator::resolve_shot_gd
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("validate_ballistic_trajectory", "fire_packet", "shooter_state", "last_fire_tick", "has_fired_before", "weapon", "profile", "claimed_hit_point", "max_hit_error_m"),
        &EodDeterministicValidator::validate_ballistic_trajectory_gd,
        DEFVAL(0.25f)
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("evaluate_penetration", "material_name", "thickness_m", "penetration_power", "damage_ratio"),
        &EodDeterministicValidator::evaluate_penetration_gd
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("compute_hybrid_damage", "weapon", "hitbox_zone", "total_distance_m", "wallbang_damage_ratio", "current_hp", "current_armor"),
        &EodDeterministicValidator::compute_hybrid_damage_gd
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("get_stance_hitbox_definitions", "stance"),
        &EodDeterministicValidator::get_stance_hitbox_definitions_gd
    );
    godot::ClassDB::bind_static_method(
        "EodDeterministicValidator",
        godot::D_METHOD("compute_ragdoll_impulse", "hitbox_zone", "hit_pos", "hit_direction", "damage_applied", "is_headshot"),
        &EodDeterministicValidator::compute_ragdoll_impulse_gd
    );

    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("encode_input_frame", "input_frame"), &EodDeterministicValidator::encode_input_frame);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("decode_input_frame", "bytes"), &EodDeterministicValidator::decode_input_frame);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("encode_player_snapshot", "snapshot"), &EodDeterministicValidator::encode_player_snapshot);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("decode_player_snapshot", "bytes"), &EodDeterministicValidator::decode_player_snapshot);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("encode_fire_event", "packet"), &EodDeterministicValidator::encode_fire_event);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("decode_fire_event", "bytes"), &EodDeterministicValidator::decode_fire_event);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("encode_hit_confirm", "packet"), &EodDeterministicValidator::encode_hit_confirm);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("decode_hit_confirm", "bytes"), &EodDeterministicValidator::decode_hit_confirm);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("encode_map_handshake", "packet"), &EodDeterministicValidator::encode_map_handshake);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("decode_map_handshake", "bytes"), &EodDeterministicValidator::decode_map_handshake);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("validate_map_handshake", "client_pkt", "server_map_name", "server_checksum_hex", "server_map_version"), &EodDeterministicValidator::validate_map_handshake_gd);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("encode_synthetic_entity_state", "state"), &EodDeterministicValidator::encode_synthetic_entity_state);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("decode_synthetic_entity_state", "bytes"), &EodDeterministicValidator::decode_synthetic_entity_state);
    godot::ClassDB::bind_static_method("EodDeterministicValidator", godot::D_METHOD("apply_gunsmith_loadout", "weapon", "loadout"), &EodDeterministicValidator::apply_gunsmith_loadout_gd);
}

godot::Dictionary EodDeterministicValidator::simulate_movement(
    const godot::Dictionary& current_state,
    const godot::Dictionary& input_frame,
    const godot::Ref<MovementProfile>& profile,
    bool is_grounded,
    float floor_y
) {
    const MovementProfileData prof = profile.is_valid() ? profile->to_config() : MovementProfileData::make_tactical_default();
    return snapshot_to_dict(simulate_movement_step(dict_to_snapshot(current_state), dict_to_input(input_frame), prof, is_grounded, floor_y));
}

godot::Dictionary EodDeterministicValidator::validate_movement(
    const godot::Dictionary& prev_state,
    const godot::Dictionary& claimed_next_state,
    const godot::Dictionary& input_frame,
    const godot::Ref<MovementProfile>& profile,
    bool was_grounded,
    float floor_y
) {
    const MovementProfileData prof = profile.is_valid() ? profile->to_config() : MovementProfileData::make_tactical_default();
    const MovementValidationResult res = validate_movement_transition(
        dict_to_snapshot(prev_state),
        dict_to_snapshot(claimed_next_state),
        dict_to_input(input_frame),
        prof,
        was_grounded,
        floor_y
    );

    godot::Dictionary out;
    out["valid"] = res.valid;
    out["reason"] = static_cast<int>(res.reason);
    out["position_error_m"] = res.position_error_m;
    out["speed_mps"] = res.speed_mps;
    out["authoritative_state"] = snapshot_to_dict(res.authoritative_state);
    return out;
}

godot::Dictionary EodDeterministicValidator::create_character_state_gd(
    const godot::Vector3& spawn_pos,
    const godot::Ref<MovementProfile>& profile
) {
    const MovementProfileData prof = profile.is_valid() ? profile->to_config() : MovementProfileData::make_tactical_default();
    return char_state_to_dict(make_initial_character_state(to_eod_v3(spawn_pos), prof));
}

godot::Dictionary EodDeterministicValidator::step_character_gd(
    const godot::Dictionary& current_state,
    const godot::Dictionary& input_frame,
    const godot::Dictionary& env_query,
    const godot::Ref<MovementProfile>& profile
) {
    const MovementProfileData prof = profile.is_valid() ? profile->to_config() : MovementProfileData::make_tactical_default();
    const CharacterStepResult res = step_character_controller(
        dict_to_char_state(current_state),
        dict_to_input(input_frame),
        dict_to_env(env_query),
        prof
    );

    godot::Dictionary out;
    out["next_state"] = char_state_to_dict(res.next_state);
    out["events"] = char_events_to_dict(res.events);
    out["override_position"] = res.override_position;
    return out;
}

godot::Dictionary EodDeterministicValidator::validate_character_step_gd(
    const godot::Dictionary& prev_state,
    const godot::Dictionary& claimed_next_snapshot,
    const godot::Dictionary& input_frame,
    const godot::Dictionary& env_query,
    const godot::Ref<MovementProfile>& profile
) {
    const MovementProfileData prof = profile.is_valid() ? profile->to_config() : MovementProfileData::make_tactical_default();
    const CharacterValidationResult res = validate_character_step(
        dict_to_char_state(prev_state),
        dict_to_snapshot(claimed_next_snapshot),
        dict_to_input(input_frame),
        dict_to_env(env_query),
        prof
    );

    godot::Dictionary out;
    out["valid"] = res.valid;
    out["reason"] = static_cast<int>(res.reason);
    out["authoritative_state"] = char_state_to_dict(res.authoritative_state);
    out["events"] = char_events_to_dict(res.events);
    out["position_error_m"] = res.position_error_m;
    out["speed_mps"] = res.speed_mps;
    return out;
}

godot::Dictionary EodDeterministicValidator::simulate_ballistic_step_gd(
    const godot::Vector3& position,
    const godot::Vector3& velocity,
    float distance_traveled_m,
    float age_seconds,
    const godot::Ref<WeaponData>& weapon,
    float dt
) {
    const WeaponDataConfig cfg = weapon.is_valid() ? weapon->to_config() : WeaponDataConfig::make_assault_rifle();
    BallisticState cur{};
    cur.position = to_eod_v3(position);
    cur.velocity = to_eod_v3(velocity);
    cur.distance_traveled_m = distance_traveled_m;
    cur.age_seconds = age_seconds;
    cur.active = true;

    const BallisticState next = simulate_ballistic_step(cur, cfg, dt);
    godot::Dictionary out;
    out["position"] = to_gd_v3(next.position);
    out["velocity"] = to_gd_v3(next.velocity);
    out["distance_traveled_m"] = next.distance_traveled_m;
    out["age_seconds"] = next.age_seconds;
    out["active"] = next.active;
    return out;
}

godot::Dictionary EodDeterministicValidator::validate_fire_event_gd(
    const godot::Dictionary& fire_packet,
    const godot::Dictionary& shooter_state,
    int last_fire_tick,
    bool has_fired_before,
    const godot::Ref<WeaponData>& weapon,
    const godot::Ref<MovementProfile>& profile
) {
    const WeaponDataConfig cfg = weapon.is_valid() ? weapon->to_config() : WeaponDataConfig::make_assault_rifle();
    const MovementProfileData prof = profile.is_valid() ? profile->to_config() : MovementProfileData::make_tactical_default();
    const FireValidationResult res = validate_fire_event(
        dict_to_fire(fire_packet),
        dict_to_snapshot(shooter_state),
        static_cast<std::uint32_t>(last_fire_tick < 0 ? 0 : last_fire_tick),
        has_fired_before,
        cfg,
        prof
    );

    godot::Dictionary out;
    out["valid"] = res.valid;
    out["reason"] = static_cast<int>(res.reason);
    out["effective_direction"] = to_gd_v3(res.effective_direction);
    out["effective_spread_rad"] = res.effective_spread_rad;
    return out;
}

godot::Dictionary EodDeterministicValidator::resolve_shot_gd(
    const godot::Dictionary& fire_packet,
    const godot::Dictionary& shooter_state,
    std::int64_t last_fire_tick,
    bool has_fired_before,
    const godot::Ref<WeaponData>& weapon,
    const godot::Ref<MovementProfile>& profile,
    std::int64_t target_id,
    const godot::Dictionary& target_state,
    float target_yaw_rad
) {
    const WeaponDataConfig cfg = weapon.is_valid() ? weapon->to_config() : WeaponDataConfig::make_assault_rifle();
    const MovementProfileData prof = profile.is_valid() ? profile->to_config() : MovementProfileData::make_tactical_default();
    const ShotResolutionResult res = resolve_deterministic_shot(
        dict_to_fire(fire_packet),
        dict_to_snapshot(shooter_state),
        static_cast<std::uint32_t>(last_fire_tick < 0 ? 0 : last_fire_tick),
        has_fired_before,
        cfg,
        prof,
        static_cast<std::uint32_t>(target_id < 0 ? 0 : target_id),
        dict_to_snapshot(target_state),
        target_yaw_rad
    );

    godot::Dictionary out;
    out["fire_valid"] = res.fire_valid;
    out["target_hit"] = res.target_hit;
    out["reject_reason"] = static_cast<int>(res.reject_reason);
    out["hit_confirm"] = hit_to_dict(res.hit_confirm);
    return out;
}

godot::Dictionary EodDeterministicValidator::validate_ballistic_trajectory_gd(
    const godot::Dictionary& fire_packet,
    const godot::Dictionary& shooter_state,
    std::int64_t last_fire_tick,
    bool has_fired_before,
    const godot::Ref<WeaponData>& weapon,
    const godot::Ref<MovementProfile>& profile,
    const godot::Vector3& claimed_hit_point,
    float max_hit_error_m
) {
    const WeaponDataConfig cfg = weapon.is_valid() ? weapon->to_config() : WeaponDataConfig::make_assault_rifle();
    const MovementProfileData prof = profile.is_valid() ? profile->to_config() : MovementProfileData::make_tactical_default();
    const BallisticTrajectoryValidationResult res = validate_ballistic_trajectory(
        dict_to_fire(fire_packet),
        dict_to_snapshot(shooter_state),
        static_cast<std::uint32_t>(last_fire_tick < 0 ? 0 : last_fire_tick),
        has_fired_before,
        cfg,
        prof,
        to_eod_v3(claimed_hit_point),
        max_hit_error_m
    );

    godot::Dictionary out;
    out["valid"] = res.valid;
    out["fire_valid"] = res.fire_valid;
    out["reject_reason"] = static_cast<int>(res.reject_reason);
    out["closest_distance_m"] = res.closest_distance_m;
    out["impact_distance_m"] = res.impact_distance_m;
    out["closest_point_on_trajectory"] = to_gd_v3(res.closest_point_on_trajectory);
    return out;
}

godot::Dictionary EodDeterministicValidator::evaluate_penetration_gd(
    const godot::String& material_name,
    float thickness_m,
    float penetration_power,
    float damage_ratio
) {
    const godot::CharString utf8 = material_name.utf8();
    const SurfaceMaterial mat = parse_surface_material(std::string_view(utf8.get_data(), static_cast<std::size_t>(utf8.length())));
    const PenetrationOutcome res = evaluate_material_penetration(mat, thickness_m, penetration_power, damage_ratio);

    godot::Dictionary out;
    out["penetrated"] = res.penetrated;
    out["remaining_penetration_power"] = res.remaining_penetration_power;
    out["remaining_damage_ratio"] = res.remaining_damage_ratio;
    out["velocity_multiplier"] = res.velocity_multiplier;
    return out;
}

godot::Dictionary EodDeterministicValidator::compute_hybrid_damage_gd(
    const godot::Ref<WeaponData>& weapon,
    int hitbox_zone,
    float total_distance_m,
    float wallbang_damage_ratio,
    float current_hp,
    float current_armor
) {
    const WeaponDataConfig cfg = weapon.is_valid() ? weapon->to_config() : WeaponDataConfig::make_assault_rifle();
    const DamageCalculationResult dmg = compute_hybrid_hit_damage(
        cfg,
        static_cast<HitboxZone>(hitbox_zone),
        total_distance_m,
        wallbang_damage_ratio,
        current_hp,
        current_armor
    );

    godot::Dictionary out;
    out["hp_damage"] = dmg.hp_damage;
    out["armor_damage"] = dmg.armor_damage;
    out["new_hp"] = dmg.new_hp;
    out["new_armor"] = dmg.new_armor;
    out["armor_broken"] = dmg.armor_broken;
    out["killed"] = dmg.killed;
    return out;
}

godot::Array EodDeterministicValidator::get_stance_hitbox_definitions_gd(int stance) {
    const auto capsules = get_stance_hitboxes(static_cast<PlayerStance>(stance));
    godot::Array arr;
    for (const auto& c : capsules) {
        const Vec3 center = (c.local_a + c.local_b) * 0.5f;
        const float seg_len = (c.local_b - c.local_a).length();
        const float total_height = seg_len + c.radius * 2.0f;

        godot::Dictionary d;
        d["zone"] = static_cast<int>(c.zone);
        d["group"] = godot::String(hitbox_zone_group_name(c.zone));
        d["local_a"] = to_gd_v3(c.local_a);
        d["local_b"] = to_gd_v3(c.local_b);
        d["center"] = to_gd_v3(center);
        d["radius"] = c.radius;
        d["height"] = total_height;
        d["damage_multiplier"] = c.damage_multiplier;
        d["armored"] = c.armored;
        arr.push_back(d);
    }
    return arr;
}

godot::Dictionary EodDeterministicValidator::compute_ragdoll_impulse_gd(
    int hitbox_zone,
    const godot::Vector3& hit_pos,
    const godot::Vector3& hit_direction,
    float damage_applied,
    bool is_headshot
) {
    const RagdollDeathImpulse imp = compute_ragdoll_death_impulse(
        static_cast<HitboxZone>(hitbox_zone),
        to_eod_v3(hit_pos),
        to_eod_v3(hit_direction),
        damage_applied,
        is_headshot
    );
    godot::Dictionary out;
    out["target_zone"] = static_cast<int>(imp.target_zone);
    out["target_group"] = godot::String(hitbox_zone_group_name(imp.target_zone));
    out["world_point"] = to_gd_v3(imp.world_point);
    out["linear_impulse"] = to_gd_v3(imp.linear_impulse);
    out["impulse_magnitude"] = imp.impulse_magnitude;
    return out;
}

godot::PackedByteArray EodDeterministicValidator::encode_input_frame(const godot::Dictionary& input_frame) {
    const InputFrame frame = dict_to_input(input_frame);
    if (!frame.is_finite_and_valid()) {
        return {};
    }
    return array_to_packed(frame.to_bytes());
}

godot::Dictionary EodDeterministicValidator::decode_input_frame(const godot::PackedByteArray& bytes) {
    InputFrame frame{};
    if (!InputFrame::deserialize(bytes.ptr(), static_cast<std::size_t>(bytes.size()), frame)) {
        return {};
    }
    return input_to_dict(frame);
}

godot::PackedByteArray EodDeterministicValidator::encode_player_snapshot(const godot::Dictionary& snapshot) {
    const PlayerStateSnapshot snap = dict_to_snapshot(snapshot);
    if (!snap.is_finite_and_valid()) {
        return {};
    }
    return array_to_packed(snap.to_bytes());
}

godot::Dictionary EodDeterministicValidator::decode_player_snapshot(const godot::PackedByteArray& bytes) {
    PlayerStateSnapshot snap{};
    if (!PlayerStateSnapshot::deserialize(bytes.ptr(), static_cast<std::size_t>(bytes.size()), snap)) {
        return {};
    }
    return snapshot_to_dict(snap);
}

godot::PackedByteArray EodDeterministicValidator::encode_fire_event(const godot::Dictionary& packet) {
    const FireEventPacket pkt = dict_to_fire(packet);
    if (!pkt.is_finite_and_valid()) {
        return {};
    }
    return array_to_packed(pkt.to_bytes());
}

godot::Dictionary EodDeterministicValidator::decode_fire_event(const godot::PackedByteArray& bytes) {
    FireEventPacket pkt{};
    if (!FireEventPacket::deserialize(bytes.ptr(), static_cast<std::size_t>(bytes.size()), pkt)) {
        return {};
    }
    return fire_to_dict(pkt);
}

godot::PackedByteArray EodDeterministicValidator::encode_hit_confirm(const godot::Dictionary& packet) {
    const HitConfirmPacket pkt = dict_to_hit(packet);
    if (!pkt.is_finite_and_valid()) {
        return {};
    }
    return array_to_packed(pkt.to_bytes());
}

godot::Dictionary EodDeterministicValidator::decode_hit_confirm(const godot::PackedByteArray& bytes) {
    HitConfirmPacket pkt{};
    if (!HitConfirmPacket::deserialize(bytes.ptr(), static_cast<std::size_t>(bytes.size()), pkt)) {
        return {};
    }
    return hit_to_dict(pkt);
}

namespace {

MapHandshakePacket dict_to_handshake(const godot::Dictionary& d) {
    MapHandshakePacket pkt{};
    pkt.protocol_version = variant_to_u32(d.get("protocol_version", static_cast<std::int64_t>(kProtocolVersion)));
    pkt.map_version = variant_to_u32(d.get("map_version", static_cast<std::int64_t>(1)));

    const godot::String hex_str = godot::String(d.get("collision_checksum_hex", godot::String()));
    if (!hex_str.is_empty()) {
        const godot::CharString hex_utf8 = hex_str.utf8();
        pkt.collision_checksum = parse_checksum_hex_u64(
            std::string_view(hex_utf8.get_data(), static_cast<std::size_t>(hex_utf8.length()))
        );
    } else {
        pkt.collision_checksum = static_cast<std::uint64_t>(static_cast<std::int64_t>(d.get("collision_checksum", 0)));
    }

    const godot::String name_str = godot::String(d.get("map_name", godot::String()));
    const godot::CharString name_utf8 = name_str.utf8();
    pkt.set_map_name(std::string_view(name_utf8.get_data(), static_cast<std::size_t>(name_utf8.length())));
    return pkt;
}

godot::Dictionary handshake_to_dict(const MapHandshakePacket& pkt) {
    godot::Dictionary d;
    d["protocol_version"] = static_cast<std::int64_t>(pkt.protocol_version);
    d["map_version"] = static_cast<std::int64_t>(pkt.map_version);
    d["collision_checksum_hex"] = godot::String(format_checksum_hex_u64(pkt.collision_checksum).c_str());
    const std::string_view sv = pkt.map_name_view();
    d["map_name"] = godot::String(std::string(sv).c_str());
    return d;
}

} // namespace

godot::PackedByteArray EodDeterministicValidator::encode_map_handshake(const godot::Dictionary& packet) {
    const MapHandshakePacket pkt = dict_to_handshake(packet);
    if (!pkt.is_finite_and_valid()) {
        return {};
    }
    return array_to_packed(pkt.to_bytes());
}

godot::Dictionary EodDeterministicValidator::decode_map_handshake(const godot::PackedByteArray& bytes) {
    MapHandshakePacket pkt{};
    if (!MapHandshakePacket::deserialize(bytes.ptr(), static_cast<std::size_t>(bytes.size()), pkt)) {
        return {};
    }
    return handshake_to_dict(pkt);
}

godot::Dictionary EodDeterministicValidator::validate_map_handshake_gd(
    const godot::Dictionary& client_pkt,
    const godot::String& server_map_name,
    const godot::String& server_checksum_hex,
    int server_map_version
) {
    const MapHandshakePacket pkt = dict_to_handshake(client_pkt);
    const godot::CharString map_utf8 = server_map_name.utf8();
    const godot::CharString hex_utf8 = server_checksum_hex.utf8();
    const std::uint64_t srv_checksum = parse_checksum_hex_u64(
        std::string_view(hex_utf8.get_data(), static_cast<std::size_t>(hex_utf8.length()))
    );
    const HandshakeValidationResult res = validate_map_handshake(
        pkt,
        std::string_view(map_utf8.get_data(), static_cast<std::size_t>(map_utf8.length())),
        srv_checksum,
        static_cast<std::uint32_t>(server_map_version < 0 ? 0 : server_map_version)
    );

    godot::Dictionary out;
    out["accepted"] = res.accepted;
    out["reason"] = static_cast<int>(res.reason);
    out["message"] = godot::String(res.message.c_str());
    return out;
}

godot::PackedByteArray EodDeterministicValidator::encode_synthetic_entity_state(const godot::Dictionary& state) {
    SyntheticEntityState s{};
    s.entity_id = variant_to_u32(state.get("entity_id", static_cast<std::int64_t>(0)));
    s.position = to_eod_v3(godot::Vector3(state.get("position", godot::Vector3())));
    s.yaw = float(state.get("yaw", 0.0f));
    s.anim_state = static_cast<EntityAnimState>(static_cast<std::int64_t>(state.get("anim_state", 0)));
    s.stance = static_cast<PlayerStance>(static_cast<std::int64_t>(state.get("stance", 0)));
    s.entity_kind = static_cast<EntityKind>(static_cast<std::int64_t>(state.get("entity_kind", 0)));
    s.flags = static_cast<std::uint8_t>(static_cast<std::int64_t>(state.get("flags", SyntheticEntityFlag::kAlive)));
    if (!s.is_finite_and_valid()) {
        return {};
    }
    return array_to_packed(s.to_bytes());
}

godot::Dictionary EodDeterministicValidator::decode_synthetic_entity_state(const godot::PackedByteArray& bytes) {
    SyntheticEntityState s{};
    if (!SyntheticEntityState::deserialize(bytes.ptr(), static_cast<std::size_t>(bytes.size()), s)) {
        return {};
    }
    godot::Dictionary d;
    d["entity_id"] = static_cast<std::int64_t>(s.entity_id);
    d["position"] = to_gd_v3(s.position);
    d["yaw"] = s.yaw;
    d["anim_state"] = static_cast<int>(s.anim_state);
    d["stance"] = static_cast<int>(s.stance);
    d["entity_kind"] = static_cast<int>(s.entity_kind);
    d["flags"] = static_cast<int>(s.flags);
    return d;
}

godot::Dictionary EodDeterministicValidator::apply_gunsmith_loadout_gd(
    const godot::Ref<WeaponData>& weapon,
    const godot::Dictionary& loadout
) {
    const WeaponDataConfig base = weapon.is_valid() ? weapon->to_config() : WeaponDataConfig::make_assault_rifle();
    GunsmithLoadout l{};
    l.weapon_id = static_cast<std::uint16_t>(variant_to_u32(loadout.get("weapon_id", static_cast<std::int64_t>(base.weapon_id))));
    l.optic = static_cast<OpticAttachment>(static_cast<std::int64_t>(loadout.get("optic", 0)));
    l.muzzle = static_cast<MuzzleAttachment>(static_cast<std::int64_t>(loadout.get("muzzle", 0)));
    l.barrel = static_cast<BarrelAttachment>(static_cast<std::int64_t>(loadout.get("barrel", 0)));
    l.underbarrel = static_cast<UnderbarrelAttachment>(static_cast<std::int64_t>(loadout.get("underbarrel", 0)));
    l.magazine = static_cast<MagazineAttachment>(static_cast<std::int64_t>(loadout.get("magazine", 0)));

    const WeaponDataConfig mod = apply_gunsmith_loadout(base, l);
    godot::Dictionary d;
    d["weapon_id"] = static_cast<int>(mod.weapon_id);
    d["base_damage"] = mod.base_damage;
    d["muzzle_velocity"] = mod.muzzle_velocity;
    d["damage_falloff_start_m"] = mod.damage_falloff_start_m;
    d["damage_falloff_end_m"] = mod.damage_falloff_end_m;
    d["recoil_pitch_rad"] = mod.recoil_pitch_rad;
    d["recoil_yaw_rad"] = mod.recoil_yaw_rad;
    d["ads_spread_rad"] = mod.ads_spread_rad;
    d["move_spread_penalty_rad"] = mod.move_spread_penalty_rad;
    d["magazine_size"] = static_cast<int>(mod.magazine_size);
    d["is_suppressed"] = l.is_suppressed();
    d["ads_speed_multiplier"] = l.ads_speed_multiplier();
    return d;
}

} // namespace eod
