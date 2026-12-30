#include "eod/shared.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <string>

namespace {

int g_failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        ++g_failures;
    }
}

bool approx(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}

void test_simulation_constants() {
    using namespace eod;
    check(kPhysicsTickRate == 60u, "kPhysicsTickRate must be 60 Hz");
    check(approx(kFixedDelta, 1.0f / 60.0f, 1e-6f), "kFixedDelta must match 1/60");
    check(approx(kGravity, 9.8f, 1e-5f), "kGravity must be 9.8");

    check(static_cast<std::uint32_t>(CollisionLayer::World) == 1u, "Layer World == 1");
    check(static_cast<std::uint32_t>(CollisionLayer::PlayerBody) == 2u, "Layer PlayerBody == 2");
    check(static_cast<std::uint32_t>(CollisionLayer::Hitboxes) == 3u, "Layer Hitboxes == 3");
    check(static_cast<std::uint32_t>(CollisionLayer::Viewmodel) == 4u, "Layer Viewmodel == 4");
    check(static_cast<std::uint32_t>(CollisionLayer::Projectiles) == 5u, "Layer Projectiles == 5");
    check(static_cast<std::uint32_t>(CollisionLayer::Triggers) == 6u, "Layer Triggers == 6");

    check(CollisionMask::kWorld == (1u << 0), "Mask World");
    check(CollisionMask::kPlayerBody == (1u << 1), "Mask PlayerBody");
    check(CollisionMask::kHitboxes == (1u << 2), "Mask Hitboxes");
    check(CollisionMask::kViewmodel == (1u << 3), "Mask Viewmodel");
    check(CollisionMask::kProjectiles == (1u << 4), "Mask Projectiles");
    check(CollisionMask::kTriggers == (1u << 5), "Mask Triggers");
    check(CollisionMask::kBallisticTrace == (CollisionMask::kWorld | CollisionMask::kHitboxes), "Mask BallisticTrace");
}

void test_packet_serialization() {
    using namespace eod;

    static_assert(InputFrame::kSerializedSize == 28u, "InputFrame wire size");
    static_assert(PlayerStateSnapshot::kSerializedSize == 38u, "PlayerStateSnapshot wire size");
    static_assert(FireEventPacket::kSerializedSize == 44u, "FireEventPacket wire size");
    static_assert(HitConfirmPacket::kSerializedSize == 52u, "HitConfirmPacket wire size");
    static_assert(InputFrame::kPacketType == PacketType::InputFrame, "InputFrame packet type");
    static_assert(PlayerStateSnapshot::kPacketType == PacketType::PlayerStateSnapshot, "Snapshot packet type");
    static_assert(FireEventPacket::kPacketType == PacketType::FireEvent, "FireEvent packet type");
    static_assert(HitConfirmPacket::kPacketType == PacketType::HitConfirm, "HitConfirm packet type");

    // Framing header round-trip and invalid version rejection
    std::array<std::uint8_t, kPacketHeaderSize> hdr_buf{};
    check(write_packet_header(hdr_buf.data(), hdr_buf.size(), PacketType::FireEvent), "Write packet header");
    PacketHeader hdr_out{};
    check(read_packet_header(hdr_buf.data(), hdr_buf.size(), hdr_out), "Read packet header");
    check(hdr_out.protocol_version == static_cast<std::uint8_t>(kProtocolVersion), "Header protocol version");
    check(hdr_out.type == PacketType::FireEvent, "Header packet type");
    hdr_buf[0] = static_cast<std::uint8_t>(kProtocolVersion + 1u);
    check(!read_packet_header(hdr_buf.data(), hdr_buf.size(), hdr_out), "Reject mismatched protocol version");

    // InputFrame round-trip
    InputFrame in{};
    in.sequence_id = 42u;
    in.delta = kFixedDelta;
    in.move_axis = {0.5f, 1.0f};
    in.yaw = -0.75f;
    in.pitch = 0.25f;
    in.buttons = InputButton::kSprint | InputButton::kFire | InputButton::kAds;

    const auto in_bytes = in.to_bytes();
    InputFrame in_out{};
    check(InputFrame::deserialize(in_bytes.data(), in_bytes.size(), in_out), "InputFrame deserialize");
    check(in_out.sequence_id == in.sequence_id, "InputFrame sequence_id");
    check(approx(in_out.delta, in.delta, 1e-7f), "InputFrame delta");
    check(approx(in_out.move_axis.x, in.move_axis.x, 1e-7f), "InputFrame move_axis.x");
    check(approx(in_out.move_axis.y, in.move_axis.y, 1e-7f), "InputFrame move_axis.y");
    check(approx(in_out.yaw, in.yaw, 1e-7f), "InputFrame yaw");
    check(approx(in_out.pitch, in.pitch, 1e-7f), "InputFrame pitch");
    check(in_out.buttons == in.buttons, "InputFrame buttons");

    // Reject truncated & NaN InputFrame
    check(!InputFrame::deserialize(in_bytes.data(), in_bytes.size() - 1u, in_out), "Reject truncated InputFrame");
    InputFrame bad_in = in;
    bad_in.yaw = std::numeric_limits<float>::quiet_NaN();
    const auto bad_bytes = bad_in.to_bytes();
    check(!InputFrame::deserialize(bad_bytes.data(), bad_bytes.size(), in_out), "Reject NaN InputFrame");

    // PlayerStateSnapshot round-trip
    PlayerStateSnapshot snap{};
    snap.tick = 123u;
    snap.position = {1.5f, 2.25f, -4.75f};
    snap.velocity = {0.0f, 3.1f, -6.4f};
    snap.stance = PlayerStance::Crouching;
    snap.flags = PlayerStateFlag::kGrounded | PlayerStateFlag::kAds | PlayerStateFlag::kAlive;
    snap.hp = 82.5f;
    snap.armor = 40.0f;

    const auto snap_bytes = snap.to_bytes();
    PlayerStateSnapshot snap_out{};
    check(PlayerStateSnapshot::deserialize(snap_bytes.data(), snap_bytes.size(), snap_out), "Snapshot deserialize");
    check(snap_out.tick == snap.tick, "Snapshot tick");
    check(approx(snap_out.position.z, snap.position.z, 1e-7f), "Snapshot pos.z");
    check(snap_out.stance == snap.stance, "Snapshot stance");
    check(snap_out.flags == snap.flags, "Snapshot flags");
    check(approx(snap_out.hp, snap.hp, 1e-6f), "Snapshot hp");
    check(approx(snap_out.armor, snap.armor, 1e-6f), "Snapshot armor");

    // FireEventPacket round-trip
    FireEventPacket fire{};
    fire.tick = 200u;
    fire.sequence_id = 77u;
    fire.shooter_id = 1001u;
    fire.weapon_id = 3u;
    fire.pellet_index = 0u;
    fire.muzzle_origin = {0.0f, 1.62f, 0.0f};
    fire.aim_direction = {0.0f, 0.0f, -1.0f};
    fire.spread_seed = 0xDEADBEEFu;

    const auto fire_bytes = fire.to_bytes();
    FireEventPacket fire_out{};
    check(FireEventPacket::deserialize(fire_bytes.data(), fire_bytes.size(), fire_out), "FireEvent deserialize");
    check(fire_out.shooter_id == fire.shooter_id, "FireEvent shooter_id");
    check(fire_out.weapon_id == fire.weapon_id, "FireEvent weapon_id");
    check(fire_out.spread_seed == fire.spread_seed, "FireEvent spread_seed");

    // HitConfirmPacket round-trip
    HitConfirmPacket hit{};
    hit.tick = 201u;
    hit.shooter_id = 1001u;
    hit.target_id = 2002u;
    hit.weapon_id = 3u;
    hit.hitbox_zone = static_cast<std::uint8_t>(HitboxZone::Head);
    hit.hit_flags = HitConfirmFlag::kHeadshot | HitConfirmFlag::kKill | HitConfirmFlag::kWallbang;
    hit.damage_applied = 115.0f;
    hit.remaining_hp = 0.0f;
    hit.remaining_armor = 15.0f;
    hit.hit_position = {0.0f, 1.62f, -20.0f};
    hit.hit_direction = {0.2f, -0.05f, -0.978f};

    const auto hit_bytes = hit.to_bytes();
    HitConfirmPacket hit_out{};
    check(HitConfirmPacket::deserialize(hit_bytes.data(), hit_bytes.size(), hit_out), "HitConfirm deserialize");
    check(hit_out.target_id == hit.target_id, "HitConfirm target_id");
    check(hit_out.hitbox_zone == hit.hitbox_zone, "HitConfirm zone");
    check(hit_out.hit_flags == hit.hit_flags, "HitConfirm flags");
    check(approx(hit_out.damage_applied, hit.damage_applied, 1e-6f), "HitConfirm damage");
    check(approx(hit_out.hit_direction.x, hit.hit_direction.x, 1e-6f), "HitConfirm hit_direction.x");
    check(approx(hit_out.hit_direction.z, hit.hit_direction.z, 1e-6f), "HitConfirm hit_direction.z");

    // MapHandshakePacket size, round-trip, and validation
    static_assert(MapHandshakePacket::kSerializedSize == 48u, "MapHandshakePacket wire size");
    static_assert(MapHandshakePacket::kPacketType == PacketType::MapHandshake, "MapHandshake packet type");

    const std::uint64_t expected_cksum = parse_checksum_hex_u64("a1b2c3d4e5f6071899887766554433221100ffeeddccbbaa0123456789abcdef");
    check(expected_cksum == 0xa1b2c3d4e5f60718ULL, "parse_checksum_hex_u64 parses leading 16 hex chars");
    check(parse_checksum_hex_u64("short") == 0u, "parse_checksum_hex_u64 rejects short string");
    check(parse_checksum_hex_u64("zzzzzzzzzzzzzzzz") == 0u, "parse_checksum_hex_u64 rejects non-hex");

    MapHandshakePacket hs{};
    hs.protocol_version = kProtocolVersion;
    hs.collision_checksum = expected_cksum;
    hs.map_version = 1u;
    hs.set_map_name("test_arena");

    const auto hs_bytes = hs.to_bytes();
    MapHandshakePacket hs_out{};
    check(MapHandshakePacket::deserialize(hs_bytes.data(), hs_bytes.size(), hs_out), "MapHandshake deserialize");
    check(hs_out.protocol_version == kProtocolVersion, "MapHandshake protocol_version");
    check(hs_out.collision_checksum == expected_cksum, "MapHandshake checksum");
    check(hs_out.map_version == 1u, "MapHandshake map_version");
    check(hs_out.map_name_view() == "test_arena", "MapHandshake map_name");
    check(!MapHandshakePacket::deserialize(hs_bytes.data(), hs_bytes.size() - 1u, hs_out), "Reject truncated MapHandshake");

    const auto hs_ok = validate_map_handshake(hs_out, "test_arena", expected_cksum, 1u);
    check(hs_ok.accepted && hs_ok.reason == HandshakeRejectReason::Accepted, "Valid handshake accepted");

    const auto hs_bad_cksum = validate_map_handshake(hs_out, "test_arena", 0xdeadbeefcafebabeULL, 1u);
    check(!hs_bad_cksum.accepted && hs_bad_cksum.reason == HandshakeRejectReason::CollisionChecksumMismatch, "Reject mismatched checksum");
    check(hs_bad_cksum.message.find("deadbeefcafebabe") != std::string::npos &&
          hs_bad_cksum.message.find("a1b2c3d4e5f60718") != std::string::npos,
          "Reject message reports both expected and received checksums");

    const auto hs_bad_map = validate_map_handshake(hs_out, "other_arena", expected_cksum, 1u);
    check(!hs_bad_map.accepted && hs_bad_map.reason == HandshakeRejectReason::MapNameMismatch, "Reject mismatched map name");

    MapHandshakePacket hs_bad_proto = hs_out;
    hs_bad_proto.protocol_version = kProtocolVersion + 1u;
    const auto hs_proto_res = validate_map_handshake(hs_bad_proto, "test_arena", expected_cksum, 1u);
    check(!hs_proto_res.accepted && hs_proto_res.reason == HandshakeRejectReason::ProtocolVersionMismatch, "Reject mismatched protocol");

    // SyntheticEntityState wire size, round-trip, and validation
    static_assert(SyntheticEntityState::kSerializedSize == 24u, "SyntheticEntityState wire size");
    static_assert(SyntheticEntityState::kPacketType == PacketType::SyntheticEntityState, "SyntheticEntityState packet type");

    SyntheticEntityState syn{};
    syn.entity_id = kBotEntityIdBase + 7u;
    syn.position = {-4.5f, 0.0f, 12.25f};
    syn.yaw = 1.57f;
    syn.anim_state = EntityAnimState::CrouchCover;
    syn.stance = PlayerStance::Crouching;
    syn.entity_kind = EntityKind::TacticalBot;
    syn.flags = SyntheticEntityFlag::kAlive | SyntheticEntityFlag::kInCover;

    const auto syn_bytes = syn.to_bytes();
    SyntheticEntityState syn_out{};
    check(SyntheticEntityState::deserialize(syn_bytes.data(), syn_bytes.size(), syn_out), "SyntheticEntityState deserialize");
    check(syn_out.entity_id == syn.entity_id, "SyntheticEntityState entity_id");
    check(approx(syn_out.position.x, syn.position.x, 1e-6f), "SyntheticEntityState pos.x");
    check(approx(syn_out.yaw, syn.yaw, 1e-6f), "SyntheticEntityState yaw");
    check(syn_out.anim_state == EntityAnimState::CrouchCover, "SyntheticEntityState anim_state");
    check(syn_out.stance == PlayerStance::Crouching, "SyntheticEntityState stance");
    check(syn_out.entity_kind == EntityKind::TacticalBot, "SyntheticEntityState entity_kind");
    check(syn_out.flags == syn.flags && syn_out.is_alive(), "SyntheticEntityState flags & alive");
    check(!SyntheticEntityState::deserialize(syn_bytes.data(), syn_bytes.size() - 1u, syn_out), "Reject truncated SyntheticEntityState");

    auto bad_enum_bytes = syn_bytes;
    bad_enum_bytes[20] = 99u; // Invalid EntityAnimState
    check(!SyntheticEntityState::deserialize(bad_enum_bytes.data(), bad_enum_bytes.size(), syn_out), "Reject invalid anim_state enum");

    SyntheticEntityState nan_syn = syn;
    nan_syn.yaw = std::numeric_limits<float>::quiet_NaN();
    const auto nan_syn_bytes = nan_syn.to_bytes();
    check(!SyntheticEntityState::deserialize(nan_syn_bytes.data(), nan_syn_bytes.size(), syn_out), "Reject NaN SyntheticEntityState yaw");
}

void test_movement_determinism_and_validation() {
    using namespace eod;
    const MovementProfileData profile = MovementProfileData::make_tactical_default();

    PlayerStateSnapshot client_state{};
    PlayerStateSnapshot server_state{};

    for (std::uint32_t t = 0u; t < 600u; ++t) {
        InputFrame input{};
        input.sequence_id = t + 1u;
        input.delta = kFixedDelta;
        input.move_axis = {0.0f, 1.0f};
        input.yaw = 0.2f * std::sin(static_cast<float>(t) * 0.02f);
        input.pitch = 0.0f;
        input.buttons = (t < 300u) ? InputButton::kSprint : InputButton::kCrouch;
        if (t == 60u) {
            input.buttons |= InputButton::kJump;
        }

        const bool grounded = client_state.is_grounded();
        const PlayerStateSnapshot next_client = simulate_movement_step(client_state, input, profile, grounded, 0.0f);
        const MovementValidationResult res = validate_movement_transition(server_state, next_client, input, profile, server_state.is_grounded(), 0.0f);

        check(res.valid, "Valid tick " + std::to_string(t));
        check(res.position_error_m == 0.0f, "Bit-exact determinism tick " + std::to_string(t));

        client_state = next_client;
        server_state = res.authoritative_state;
    }

    check(client_state.tick == 600u, "600 ticks completed");
    check(client_state.position.z < -10.0f, "Player moved forward along -Z");

    // Speed-hack rejection
    InputFrame hack_input{};
    hack_input.sequence_id = 601u;
    hack_input.delta = kFixedDelta;
    hack_input.move_axis = {0.0f, 1.0f};
    PlayerStateSnapshot hacked = client_state;
    hacked.velocity = {0.0f, 0.0f, -50.0f};
    hacked.position.z -= 50.0f * kFixedDelta;
    const auto speed_res = validate_movement_transition(server_state, hacked, hack_input, profile, true, 0.0f);
    check(!speed_res.valid && speed_res.reason == MovementRejectReason::SpeedExceeded, "Speed hack rejected");

    // Teleport rejection
    PlayerStateSnapshot teleported = simulate_movement_step(server_state, hack_input, profile, true, 0.0f);
    teleported.position.x += 5.0f;
    const auto tp_res = validate_movement_transition(server_state, teleported, hack_input, profile, true, 0.0f);
    check(!tp_res.valid && tp_res.reason == MovementRejectReason::PositionMismatch, "Teleport rejected");

    // Invalid delta rejection
    InputFrame bad_delta = hack_input;
    bad_delta.delta = 0.25f;
    const auto delta_res = validate_movement_transition(server_state, teleported, bad_delta, profile, true, 0.0f);
    check(!delta_res.valid && delta_res.reason == MovementRejectReason::InvalidDelta, "Invalid delta rejected");
}

void test_ballistics_and_hitboxes() {
    using namespace eod;
    const WeaponDataConfig rifle = WeaponDataConfig::make_assault_rifle();
    const MovementProfileData profile = MovementProfileData::make_tactical_default();

    // Deterministic spread from seed
    const Vec3 d1 = compute_deterministic_spread_direction({0.0f, 0.0f, -1.0f}, 0.02f, 123456u);
    const Vec3 d2 = compute_deterministic_spread_direction({0.0f, 0.0f, -1.0f}, 0.02f, 123456u);
    const Vec3 d3 = compute_deterministic_spread_direction({0.0f, 0.0f, -1.0f}, 0.02f, 999999u);
    check(d1.x == d2.x && d1.y == d2.y && d1.z == d2.z, "Deterministic spread same seed");
    check(d1.x != d3.x || d1.y != d3.y, "Different seed yields different spread");

    // Gravity drop & drag check
    BallisticState b{};
    b.position = {0.0f, 1.62f, 0.0f};
    b.velocity = {0.0f, 0.0f, -rifle.muzzle_velocity};
    const float initial_speed = b.velocity.length();
    for (int i = 0; i < 15; ++i) {
        b = simulate_ballistic_step(b, rifle, kFixedDelta);
    }
    check(b.position.y < 1.62f, "Projectile drops under gravity");
    check(b.velocity.length() < initial_speed, "Projectile slows down under drag");

    // Fire rate enforcement
    PlayerStateSnapshot shooter{};
    shooter.tick = 100u;
    shooter.position = {0.0f, 0.0f, 0.0f};
    shooter.flags = PlayerStateFlag::kGrounded | PlayerStateFlag::kAds | PlayerStateFlag::kAlive;

    FireEventPacket fire{};
    fire.tick = 100u;
    fire.shooter_id = 1u;
    fire.weapon_id = rifle.weapon_id;
    fire.muzzle_origin = {0.0f, 1.62f, 0.0f};
    fire.aim_direction = {0.0f, 0.0f, -1.0f};
    fire.spread_seed = 1u;

    const auto rapid = validate_fire_event(fire, shooter, 99u, true, rifle, profile);
    check(!rapid.valid && rapid.reason == FireRejectReason::FireRateExceeded, "Fire rate limit enforced");

    // Muzzle offset anti-cheat
    FireEventPacket bad_muzzle = fire;
    bad_muzzle.muzzle_origin = {10.0f, 1.62f, 0.0f};
    const auto muzzle_check = validate_fire_event(bad_muzzle, shooter, 0u, false, rifle, profile);
    check(!muzzle_check.valid && muzzle_check.reason == FireRejectReason::MuzzleOffsetInvalid, "Muzzle offset rejected");

    // Hitbox headshot check (standing target at -20m with ADS DMR)
    const WeaponDataConfig dmr = WeaponDataConfig::make_marksman_rifle();
    PlayerStateSnapshot target{};
    target.tick = 100u;
    target.position = {0.0f, 0.0f, -20.0f};
    target.stance = PlayerStance::Standing;
    target.hp = 100.0f;
    target.armor = 50.0f;
    target.flags = PlayerStateFlag::kGrounded | PlayerStateFlag::kAlive;

    FireEventPacket dmr_fire = fire;
    dmr_fire.weapon_id = dmr.weapon_id;
    // Slight upward aim compensates tiny drop over 20m.
    dmr_fire.aim_direction = Vec3{0.0f, 0.001f, -1.0f}.normalized_or_zero();

    const ShotResolutionResult shot = resolve_deterministic_shot(dmr_fire, shooter, 0u, false, dmr, profile, 2u, target, 0.0f);
    check(shot.fire_valid, "DMR fire valid");
    check(shot.target_hit, "DMR hits standing target head");
    check(shot.hit_confirm.hitbox_zone == static_cast<std::uint8_t>(HitboxZone::Head), "Hitbox zone is Head");
    check((shot.hit_confirm.hit_flags & HitConfirmFlag::kHeadshot) != 0u, "Headshot flag set");
    check((shot.hit_confirm.hit_flags & HitConfirmFlag::kKill) != 0u, "Kill flag set on DMR headshot");

    // Same shot misses if target is crouching
    target.stance = PlayerStance::Crouching;
    const ShotResolutionResult crouch_shot = resolve_deterministic_shot(dmr_fire, shooter, 0u, false, dmr, profile, 2u, target, 0.0f);
    check(crouch_shot.fire_valid && !crouch_shot.target_hit, "Head-level shot passes over crouching target");

    // Armor absorption check
    const DamageCalculationResult dmg_armored = compute_ballistic_damage(
        30.0f, 0.5f, 25.0f, 80.0f, 10.0f, 1.0f, 2.0f, HitboxZone::UpperTorso, true, 0.5f, 100.0f, 50.0f
    );
    const DamageCalculationResult dmg_unarmored = compute_ballistic_damage(
        30.0f, 0.5f, 25.0f, 80.0f, 10.0f, 1.0f, 2.0f, HitboxZone::UpperTorso, true, 0.5f, 100.0f, 0.0f
    );
    check(dmg_armored.hp_damage < dmg_unarmored.hp_damage, "Armor reduces HP damage");
    check(dmg_armored.armor_damage > 0.0f, "Armor absorbs durability");

    // Ballistic trajectory validation: accept point on true parabolic curve, reject lateral spoof
    BallisticState sim_proj{};
    sim_proj.position = dmr_fire.muzzle_origin;
    const auto dmr_val = validate_fire_event(dmr_fire, shooter, 0u, false, dmr, profile);
    check(dmr_val.valid, "DMR validation succeeded");
    sim_proj.velocity = dmr_val.effective_direction * dmr.muzzle_velocity;
    for (int i = 0; i < 6; ++i) {
        sim_proj = simulate_ballistic_step(sim_proj, dmr, kFixedDelta);
    }
    const auto traj_ok = validate_ballistic_trajectory(dmr_fire, shooter, 0u, false, dmr, profile, sim_proj.position, 0.05f);
    check(traj_ok.fire_valid && traj_ok.valid && traj_ok.closest_distance_m < 1e-4f, "Trajectory accepts exact ballistic point");

    Vec3 spoof_point = sim_proj.position;
    spoof_point.x += 2.0f;
    const auto traj_bad = validate_ballistic_trajectory(dmr_fire, shooter, 0u, false, dmr, profile, spoof_point, 0.25f);
    check(traj_bad.fire_valid && !traj_bad.valid && traj_bad.closest_distance_m > 1.5f, "Trajectory rejects off-curve spoof");
}

void test_character_controller() {
    using namespace eod;
    const MovementProfileData profile = MovementProfileData::make_tactical_default();
    CharacterEnvQuery env{};
    env.is_grounded = true;
    env.floor_y = 0.0f;
    env.use_external_collision = false;

    // 1. Walk -> Sprint -> Tactical Sprint (stamina drain)
    CharacterKinematicsState st = make_initial_character_state({0.0f, 0.0f, 0.0f}, profile);
    InputFrame in{};
    in.delta = kFixedDelta;
    in.move_axis = {0.0f, 1.0f};
    in.buttons = InputButton::kTacticalSprint;

    bool saw_state_changed = false;
    for (int i = 0; i < 30; ++i) {
        in.sequence_id = static_cast<std::uint32_t>(i + 1);
        const auto res = step_character_controller(st, in, env, profile);
        if (res.events.state_changed) {
            saw_state_changed = true;
        }
        st = res.next_state;
    }
    check(saw_state_changed, "state_changed event fired on TacticalSprint");
    check(st.movement_state == MovementState::TacticalSprint, "Reached TacticalSprint state");
    check(st.tactical_sprint_stamina < profile.tactical_sprint_duration, "TacticalSprint consumes stamina");
    check(std::fabs(st.snapshot.velocity.z) > profile.sprint_speed, "TacticalSprint exceeds regular sprint speed");

    // 2. Slide entry + speed decay curve + slide_started event
    in.buttons = InputButton::kCrouch;
    in.sequence_id = 31u;
    const auto slide_enter = step_character_controller(st, in, env, profile);
    check(slide_enter.events.slide_started, "slide_started event emitted");
    check(slide_enter.next_state.movement_state == MovementState::Slide, "Entered Slide state");
    const float slide_start_spd = std::sqrt(
        slide_enter.next_state.snapshot.velocity.x * slide_enter.next_state.snapshot.velocity.x +
        slide_enter.next_state.snapshot.velocity.z * slide_enter.next_state.snapshot.velocity.z
    );
    st = slide_enter.next_state;
    for (int i = 0; i < 20; ++i) {
        in.sequence_id = static_cast<std::uint32_t>(32 + i);
        const auto res = step_character_controller(st, in, env, profile);
        st = res.next_state;
    }
    const float slide_mid_spd = std::sqrt(
        st.snapshot.velocity.x * st.snapshot.velocity.x + st.snapshot.velocity.z * st.snapshot.velocity.z
    );
    check(slide_mid_spd < slide_start_spd, "Slide speed decays over time");
    check(st.current_capsule_height < profile.standing_height, "Capsule shrinks smoothly during slide/crouch");

    // 3. Ceiling clearance anti-penetration when releasing crouch under low ceiling
    CharacterEnvQuery low_ceil = env;
    low_ceil.ceiling_blocked = true;
    low_ceil.max_available_height = 1.30f;
    in.buttons = InputButton::kNone;
    for (int i = 0; i < 60; ++i) {
        in.sequence_id = static_cast<std::uint32_t>(100 + i);
        const auto res = step_character_controller(st, in, low_ceil, profile);
        st = res.next_state;
    }
    check(st.current_capsule_height <= low_ceil.max_available_height - profile.ceiling_clearance_margin + 1e-3f,
          "Capsule does not penetrate low ceiling");
    check(st.snapshot.stance == PlayerStance::Crouching, "Remains crouched under low ceiling");

    // 4. Coyote time jump (within 0.12s succeeds, after expiry fails)
    CharacterKinematicsState coyote_st = make_initial_character_state({0.0f, 1.0f, 0.0f}, profile);
    coyote_st.coyote_timer = profile.coyote_time_sec;
    CharacterEnvQuery air_env{};
    air_env.is_grounded = false;
    air_env.floor_y = 0.0f;
    InputFrame air_in{};
    air_in.delta = kFixedDelta;
    air_in.sequence_id = 1u;
    air_in.buttons = InputButton::kNone;
    coyote_st = step_character_controller(coyote_st, air_in, air_env, profile).next_state; // 1 tick off ledge
    air_in.sequence_id = 2u;
    air_in.buttons = InputButton::kJump;
    const auto coyote_jump = step_character_controller(coyote_st, air_in, air_env, profile);
    check(coyote_jump.events.jumped && coyote_jump.next_state.snapshot.velocity.y > 0.0f, "Coyote time jump succeeds");

    CharacterKinematicsState expired_st = make_initial_character_state({0.0f, 1.0f, 0.0f}, profile);
    expired_st.coyote_timer = 0.0f;
    const auto expired_jump = step_character_controller(expired_st, air_in, air_env, profile);
    check(!expired_jump.events.jumped, "Jump rejected after coyote time expires");

    // 5. Light air-strafe allows lateral steering without runaway speed
    CharacterKinematicsState air_st = make_initial_character_state({0.0f, 3.0f, 0.0f}, profile);
    air_st.snapshot.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kGrounded);
    air_st.was_grounded = false;
    air_st.coyote_timer = 0.0f;
    InputFrame strafe_in{};
    strafe_in.delta = kFixedDelta;
    strafe_in.move_axis = {1.0f, 0.0f}; // strafe right
    for (int i = 0; i < 15; ++i) {
        strafe_in.sequence_id = static_cast<std::uint32_t>(i + 1);
        air_st = step_character_controller(air_st, strafe_in, air_env, profile).next_state;
    }
    check(air_st.snapshot.velocity.x > 0.2f, "Air-strafe adds lateral velocity");
    check(air_st.snapshot.velocity.x <= profile.air_strafe_max_speed + 0.05f, "Air-strafe capped cleanly");

    // 6. Landing event emission
    CharacterKinematicsState fall_st = make_initial_character_state({0.0f, 0.02f, 0.0f}, profile);
    fall_st.was_grounded = false;
    fall_st.snapshot.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kGrounded);
    fall_st.snapshot.velocity.y = -6.0f;
    const auto land_res = step_character_controller(fall_st, {1u, kFixedDelta, {}, 0.0f, 0.0f, 0u}, env, profile);
    check(land_res.events.landed && land_res.events.landing_impact_speed > 5.0f, "Landing event emitted with impact speed");

    // 7. Dual-raycast Mantle / Vault (lower hit + upper clear triggers; both hit blocks)
    CharacterKinematicsState mantle_st = make_initial_character_state({0.0f, 0.0f, 0.0f}, profile);
    CharacterEnvQuery mantle_env = env;
    mantle_env.lower_ray_hit = true;
    mantle_env.lower_ray_point = {0.0f, 0.55f, -0.7f};
    mantle_env.lower_ray_normal = {0.0f, 0.0f, 1.0f};
    mantle_env.upper_ray_hit = false;
    mantle_env.has_ledge_top = true;
    mantle_env.ledge_top_y = 1.0f;
    mantle_env.ledge_is_thin_vault = true;

    InputFrame fwd_in{};
    fwd_in.delta = kFixedDelta;
    fwd_in.move_axis = {0.0f, 1.0f};
    const auto vault_start = step_character_controller(mantle_st, fwd_in, mantle_env, profile);
    check(vault_start.override_position && vault_start.events.mantle_started, "Vault triggered on dual-raycast pattern");
    check(vault_start.next_state.movement_state == MovementState::Vault, "State is Vault for thin obstacle");

    mantle_env.upper_ray_hit = true; // blocked by tall wall
    const auto wall_blocked = step_character_controller(mantle_st, fwd_in, mantle_env, profile);
    check(!wall_blocked.events.mantle_started, "Tall wall blocks mantle/vault");
}

void test_hybrid_ballistics_and_penetration() {
    using namespace eod;
    const WeaponDataConfig rifle = WeaponDataConfig::make_assault_rifle();

    // 1. Hitbox multipliers (Head > Stomach > Torso > Arms > Legs) & drop-off curve
    check(rifle.get_hitbox_multiplier(HitboxZone::Head) > rifle.get_hitbox_multiplier(HitboxZone::LowerTorso), "Head > Stomach mult");
    check(rifle.get_hitbox_multiplier(HitboxZone::LowerTorso) > rifle.get_hitbox_multiplier(HitboxZone::UpperTorso), "Stomach > Torso mult");
    check(rifle.get_hitbox_multiplier(HitboxZone::UpperTorso) > rifle.get_hitbox_multiplier(HitboxZone::LeftArm), "Torso > Arms mult");
    check(rifle.get_hitbox_multiplier(HitboxZone::LeftArm) > rifle.get_hitbox_multiplier(HitboxZone::LeftLeg), "Arms > Legs mult");
    check(approx(rifle.evaluate_damage_dropoff(10.0f), 1.0f), "No drop-off inside start range");
    check(rifle.evaluate_damage_dropoff(60.0f) < 1.0f, "Drop-off reduces damage at 60m");
    check(approx(rifle.evaluate_damage_dropoff(200.0f), rifle.min_damage_ratio), "Drop-off clamps at min_damage_ratio");

    // 2. Material penetration (Wood > SheetMetal > Concrete; thick concrete stops bullet)
    check(parse_surface_material("legno") == SurfaceMaterial::Wood, "Parse legno -> Wood");
    check(parse_surface_material("sheet_metal") == SurfaceMaterial::SheetMetal, "Parse sheet_metal -> SheetMetal");
    check(parse_surface_material("cemento") == SurfaceMaterial::Concrete, "Parse cemento -> Concrete");

    const auto wood_pen = evaluate_material_penetration(SurfaceMaterial::Wood, 0.16f, rifle.penetration_power, 1.0f);
    const auto metal_pen = evaluate_material_penetration(SurfaceMaterial::SheetMetal, 0.16f, rifle.penetration_power, 1.0f);
    const auto conc_block = evaluate_material_penetration(SurfaceMaterial::Concrete, 1.0f, rifle.penetration_power, 1.0f);
    check(wood_pen.penetrated && wood_pen.remaining_damage_ratio < 1.0f, "Rifle penetrates 16cm wood with reduced damage");
    check(metal_pen.penetrated && metal_pen.remaining_damage_ratio < wood_pen.remaining_damage_ratio, "Sheet metal attenuates more than wood");
    check(!conc_block.penetrated, "1m concrete stops rifle bullet");

    // 3. HybridBallisticPool: instant hitscan under 25m
    HybridBallisticPool pool;
    auto close_query = [](const Vec3& a, const Vec3& b, std::uint32_t) -> HybridSegmentHit {
        HybridSegmentHit h{};
        if (a.z >= -15.0f && b.z <= -15.0f) {
            h.hit = true;
            h.is_player_hitbox = true;
            h.target_id = 42u;
            h.hitbox_zone = HitboxZone::UpperTorso;
            h.entry_point = {0.0f, 1.5f, -15.0f};
            h.distance_along_segment_m = std::fabs(a.z - (-15.0f));
            h.target_hp = 100.0f;
            h.target_armor = 0.0f;
        }
        return h;
    };
    const auto close_res = pool.fire_hybrid_shot(1u, 1u, rifle, {0.0f, 1.5f, 0.0f}, {0.0f, 0.0f, -1.0f}, close_query);
    check(close_res.hitscan_hit_player && !close_res.handed_off_to_projectile, "Under 25m resolves as instant hitscan");
    check(pool.active_count() == 0u, "Hitscan spawns zero projectiles");

    // 4. HybridBallisticPool: wallbang through 0.16m wood panel hitting target at 18m with reduced damage
    auto wallbang_query = [](const Vec3& a, const Vec3& b, std::uint32_t) -> HybridSegmentHit {
        HybridSegmentHit h{};
        if (a.z >= -8.0f && b.z <= -8.0f) {
            h.hit = true;
            h.surface_material = SurfaceMaterial::Wood;
            h.entry_point = {0.0f, 1.5f, -8.0f};
            h.exit_point = {0.0f, 1.5f, -8.16f};
            h.distance_along_segment_m = std::fabs(a.z - (-8.0f));
            h.thickness_m = 0.16f;
            return h;
        }
        if (a.z >= -18.0f && b.z <= -18.0f) {
            h.hit = true;
            h.is_player_hitbox = true;
            h.target_id = 99u;
            h.hitbox_zone = HitboxZone::UpperTorso;
            h.entry_point = {0.0f, 1.5f, -18.0f};
            h.distance_along_segment_m = std::fabs(a.z - (-18.0f));
            h.target_hp = 100.0f;
            h.target_armor = 0.0f;
        }
        return h;
    };
    const auto wb_res = pool.fire_hybrid_shot(1u, 2u, rifle, {0.0f, 1.5f, 0.0f}, {0.0f, 0.0f, -1.0f}, wallbang_query);
    check(wb_res.hitscan_hit_player && wb_res.penetrations_performed == 1u, "Wallbang penetrates wood panel and hits target");
    check(wb_res.hit_count == 2u && wb_res.hits[1].is_wallbang, "Wallbang flag set on player hit");
    check(wb_res.hits[1].damage.hp_damage < rifle.base_damage, "Wallbang damage reduced by wood thickness");

    // 5. HybridBallisticPool: hand-off to physical projectile with bullet drop beyond 25m
    auto far_empty = [](const Vec3&, const Vec3&, std::uint32_t) -> HybridSegmentHit { return {}; };
    const auto far_res = pool.fire_hybrid_shot(1u, 3u, rifle, {0.0f, 1.62f, 0.0f}, {0.0f, 0.0f, -1.0f}, far_empty);
    check(!far_res.hitscan_hit_player && far_res.handed_off_to_projectile, "Shot beyond 25m hands off to physical projectile");
    check(pool.active_count() == 1u, "One active pooled projectile");
    const std::size_t slot_idx = far_res.spawned_slot_index;
    for (int i = 0; i < 6; ++i) {
        pool.step_active_projectiles(kFixedDelta, far_empty, [](const HybridHitReport&) {});
    }
    check(pool.slot(slot_idx).position.y < 1.62f, "Physical projectile experiences bullet drop beyond 25m");
    check(pool.slot(slot_idx).distance_traveled_m > 60.0f, "Projectile traveled past 60m");

    // 6. Hitbox group mapping & ragdoll death impulse clamping
    check(std::string(hitbox_zone_group_name(HitboxZone::Head)) == "Head", "Head group");
    check(std::string(hitbox_zone_group_name(HitboxZone::UpperTorso)) == "Torso", "Torso group");
    check(std::string(hitbox_zone_group_name(HitboxZone::LowerTorso)) == "Stomach", "Stomach group");
    check(std::string(hitbox_zone_group_name(HitboxZone::LeftArm)) == "Arms", "Arms group");
    check(std::string(hitbox_zone_group_name(HitboxZone::RightLeg)) == "Legs", "Legs group");

    const auto body_imp = compute_ragdoll_death_impulse(HitboxZone::UpperTorso, {0.0f, 1.25f, -10.0f}, {0.0f, 0.0f, -1.0f}, 30.0f, false);
    const auto hs_imp = compute_ragdoll_death_impulse(HitboxZone::Head, {0.0f, 1.62f, -10.0f}, {0.0f, 0.0f, -1.0f}, 120.0f, true);
    check(hs_imp.impulse_magnitude > body_imp.impulse_magnitude, "Headshot ragdoll impulse > torso impulse");
    check(hs_imp.impulse_magnitude <= 22.0f && body_imp.impulse_magnitude >= 4.5f, "Ragdoll impulses safely clamped");
    check(hs_imp.linear_impulse.z < 0.0f, "Ragdoll impulse follows bullet direction");

    // 7. BOCW constants & Gunsmith attachment modifiers
    check(approx(kBocwMaxHp, 150.0f), "BOCW max HP is 150");
    const WeaponDataConfig base_ar = WeaponDataConfig::make_assault_rifle();
    const GunsmithLoadout stealth = GunsmithLoadout::make_stealth_preset();
    const GunsmithLoadout task_force = GunsmithLoadout::make_task_force_preset();
    const WeaponDataConfig stealth_ar = apply_gunsmith_loadout(base_ar, stealth);
    const WeaponDataConfig tf_ar = apply_gunsmith_loadout(base_ar, task_force);

    check(stealth.is_suppressed() && !task_force.is_suppressed(), "Suppressor flag matches loadout");
    check(stealth_ar.recoil_pitch_rad < base_ar.recoil_pitch_rad && stealth_ar.recoil_yaw_rad < base_ar.recoil_yaw_rad,
          "Field Agent Grip reduces recoil pitch & yaw");
    check(tf_ar.base_damage > base_ar.base_damage && tf_ar.muzzle_velocity > base_ar.muzzle_velocity,
          "Task Force barrel boosts damage & velocity");
    check(tf_ar.magazine_size > base_ar.magazine_size, "ExtendedMag increases magazine capacity");
}

} // namespace

int main() {
    test_simulation_constants();
    test_packet_serialization();
    test_movement_determinism_and_validation();
    test_ballistics_and_hitboxes();
    test_character_controller();
    test_hybrid_ballistics_and_penetration();

    if (g_failures > 0) {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }

    std::cout << "[PASS] All eod_shared_tests passed.\n";
    return 0;
}
