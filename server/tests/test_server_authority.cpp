#include "bot_ai.hpp"
#include "lag_compensation.hpp"
#include "mp_game_mode.hpp"
#include "room_manager.hpp"
#include "server_authority.hpp"
#include "wave_director.hpp"

#include <cmath>
#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        ++g_failures;
    }
}

} // namespace

int main() {
    using namespace eod;
    using namespace eod::server;

    ServerAuthority server;
    const MovementProfileData profile = MovementProfileData::make_tactical_default();
    const WeaponDataConfig dmr = WeaponDataConfig::make_marksman_rifle();

    server.register_peer(1u, {0.0f, 0.0f, 0.0f});
    server.register_peer(2u, {0.0f, 0.0f, -18.0f});

    // Authoritative movement acceptance
    InputFrame in{};
    in.sequence_id = 1u;
    in.delta = kFixedDelta;
    in.move_axis = {0.0f, 1.0f};
    in.buttons = InputButton::kAds;

    const PeerTrack* p1 = server.get_peer(1u);
    check(p1 != nullptr, "Peer 1 registered");
    const PlayerStateSnapshot predicted = simulate_movement_step(p1->authoritative_state, in, profile, true, 0.0f);
    const MovementValidationResult mv = server.process_input_frame(1u, in, predicted, profile, 0.0f);
    check(mv.valid && mv.position_error_m == 0.0f, "Server accepts matching client step");

    // Authoritative fire event & kill tracking
    FireEventPacket fire{};
    fire.tick = 10u;
    fire.sequence_id = 2u;
    fire.shooter_id = 1u;
    fire.weapon_id = dmr.weapon_id;
    fire.muzzle_origin = {mv.authoritative_state.position.x, 1.62f, mv.authoritative_state.position.z};
    fire.aim_direction = Vec3{0.0f, 0.001f, -1.0f}.normalized_or_zero();
    fire.spread_seed = 42u;

    const ShotResolutionResult shot = server.process_fire_event(fire, dmr, profile, 2u, 0.0f);
    check(shot.fire_valid && shot.target_hit, "Server confirms valid DMR hit");

    const PeerTrack* p2 = server.get_peer(2u);
    check(p2 != nullptr && !p2->authoritative_state.is_alive(), "Target marked dead after headshot");

    // Reject subsequent shot violating fire rate
    fire.tick = 11u;
    const ShotResolutionResult rapid = server.process_fire_event(fire, dmr, profile, 2u, 0.0f);
    check(!rapid.fire_valid && rapid.reject_reason == FireRejectReason::FireRateExceeded, "Server rejects rapid fire");

    // Full character-controller validation using exact same shared step_character_controller()
    server.register_peer(3u, {0.0f, 0.0f, 0.0f});
    CharacterEnvQuery env{};
    env.is_grounded = true;
    env.floor_y = 0.0f;
    env.use_external_collision = false;

    InputFrame tac_in{};
    tac_in.delta = kFixedDelta;
    tac_in.move_axis = {0.0f, 1.0f};
    tac_in.buttons = InputButton::kTacticalSprint;

    for (std::uint32_t t = 1u; t <= 20u; ++t) {
        tac_in.sequence_id = t;
        const PeerTrack* p3 = server.get_peer(3u);
        const auto client_step = step_character_controller(p3->character_state, tac_in, env, profile);
        const auto val = server.process_character_input(3u, tac_in, client_step.next_state.snapshot, env, profile);
        check(val.valid && val.position_error_m == 0.0f, "Server validates identical character step");
    }

    // Reject spoofed teleport during character input validation
    tac_in.sequence_id = 21u;
    const PeerTrack* p3_before = server.get_peer(3u);
    auto spoof_step = step_character_controller(p3_before->character_state, tac_in, env, profile);
    spoof_step.next_state.snapshot.position.x += 3.0f;
    const auto reject_tp = server.process_character_input(3u, tac_in, spoof_step.next_state.snapshot, env, profile);
    check(!reject_tp.valid && reject_tp.reason == CharacterRejectReason::PositionMismatch, "Server rejects character teleport");

    // Authoritative hybrid ballistics (hitscan under 25m + physical projectile beyond 25m)
    const WeaponDataConfig rifle = WeaponDataConfig::make_assault_rifle();
    auto empty_q = [](const Vec3&, const Vec3&, std::uint32_t) -> HybridSegmentHit { return {}; };
    const auto far = server.fire_authoritative_hybrid(1u, 30u, rifle, {0.0f, 1.62f, 0.0f}, {0.0f, 0.0f, -1.0f}, empty_q);
    check(far.handed_off_to_projectile && server.active_projectile_count() == 1u, "Server queues long-range projectile");
    bool long_hit_received = false;
    auto target_60m_q = [](const Vec3& a, const Vec3& b, std::uint32_t) -> HybridSegmentHit {
        HybridSegmentHit h{};
        if (a.z >= -60.0f && b.z <= -60.0f) {
            h.hit = true;
            h.is_player_hitbox = true;
            h.target_id = 2u;
            h.hitbox_zone = HitboxZone::UpperTorso;
            h.entry_point = {0.0f, 1.55f, -60.0f};
            h.distance_along_segment_m = std::fabs(a.z - (-60.0f));
            h.target_hp = 100.0f;
            h.target_armor = 0.0f;
        }
        return h;
    };
    for (int i = 0; i < 10; ++i) {
        server.tick_authoritative_ballistics(kFixedDelta, target_60m_q, [&](const HybridHitReport& r) {
            if (r.is_player_hit && r.target_id == 2u) {
                long_hit_received = true;
            }
        });
    }
    check(long_hit_received && server.active_projectile_count() == 0u, "Server resolves 60m projectile hit and returns slot");

    // Authoritative multi-zone damage & HitConfirmPacket generation (normal -> armor -> headshot kill)
    server.register_peer(4u, {0.0f, 0.0f, -12.0f});
    const HitConfirmPacket torso_hit = server.apply_authoritative_hit(
        1u, 4u, rifle, HitboxZone::UpperTorso, 12.0f, 1.0f, {0.0f, 1.25f, -12.0f}, {0.0f, 0.0f, -1.0f}, 40u, false
    );
    check((torso_hit.hit_flags & HitConfirmFlag::kKill) == 0u, "Single torso hit does not kill");
    check(torso_hit.remaining_hp < 100.0f && torso_hit.remaining_armor < 100.0f, "Torso hit damages HP and armor");
    check(torso_hit.hit_direction.z < -0.9f, "HitConfirmPacket preserves hit direction");

    const WeaponDataConfig dmr_kill = WeaponDataConfig::make_marksman_rifle();
    const HitConfirmPacket hs_wb_kill = server.apply_authoritative_hit(
        1u, 4u, dmr_kill, HitboxZone::Head, 12.0f, 0.85f, {0.0f, 1.62f, -12.0f}, {0.0f, 0.0f, -1.0f}, 45u, true
    );
    check((hs_wb_kill.hit_flags & HitConfirmFlag::kHeadshot) != 0u, "Headshot flag set");
    check((hs_wb_kill.hit_flags & HitConfirmFlag::kWallbang) != 0u, "Wallbang flag set");
    check((hs_wb_kill.hit_flags & HitConfirmFlag::kKill) != 0u, "Kill flag set at 0 HP");
    check(hs_wb_kill.remaining_hp == 0.0f, "Victim HP clamped to 0");
    check(!server.get_peer(4u)->authoritative_state.is_alive(), "Server marks victim dead");

    // --- Lag Compensation (Rewind ~200 ms) ---
    ServerAuthority lc_server;
    LagCompensationHistory lc_history;
    lc_server.register_peer(10u, {0.0f, 0.0f, 0.0f});
    lc_server.register_peer(20u, {0.0f, 0.0f, -15.0f});

    // Target strafes right (+X) across ticks 10..22 so at tick 16 it was at x=0.0,
    // while at current tick 22 it has moved to x=+1.5m (far outside shot line x=0.0).
    for (std::uint32_t t = 10u; t <= 22u; ++t) {
        const float x = static_cast<float>(static_cast<int>(t) - 16) * 0.25f;
        const Vec3 pos{x, 0.0f, -15.0f};
        lc_server.register_peer(20u, pos);
        lc_history.record_tick(20u, t, pos, 0.0f, PlayerStance::Standing, true);
    }
    const Vec3 present_pos_20 = lc_server.get_peer(20u)->authoritative_state.position;
    check(present_pos_20.x > 1.0f, "Target moved away in present time");

    FireEventPacket rewound_fire{};
    rewound_fire.tick = 16u; // 100 ms ago (6 ticks behind tick 22)
    rewound_fire.sequence_id = 1u;
    rewound_fire.shooter_id = 10u;
    rewound_fire.weapon_id = dmr_kill.weapon_id;
    rewound_fire.muzzle_origin = {0.0f, 1.62f, 0.0f};
    rewound_fire.aim_direction = Vec3{0.0f, 0.001f, -1.0f}.normalized_or_zero();
    rewound_fire.spread_seed = 7u;

    // Without rewind: misses present target at x=+1.5m.
    const auto no_rewind_res = lc_server.process_fire_event(rewound_fire, dmr_kill, profile, 20u, 0.0f);
    check(!no_rewind_res.target_hit, "Shot misses moving target without lag compensation");

    // With rewind to tick 16 (using a fresh ADS shooter so fire-rate/hip-spread don't interfere):
    // hits historical hitbox at x=0.0 AND strictly restores present position x=+1.5m!
    lc_server.register_peer(11u, {0.0f, 0.0f, 0.0f});
    InputFrame ads_in{};
    ads_in.sequence_id = 1u;
    ads_in.delta = kFixedDelta;
    ads_in.buttons = InputButton::kAds;
    const auto ads_step = simulate_movement_step(lc_server.get_peer(11u)->authoritative_state, ads_in, profile, true, 0.0f);
    (void)lc_server.process_input_frame(11u, ads_in, ads_step, profile, 0.0f);

    rewound_fire.shooter_id = 11u;
    rewound_fire.tick = 16u;
    rewound_fire.sequence_id = 2u;
    const auto rewind_res = lc_server.process_fire_event_with_rewind(rewound_fire, 22u, lc_history, dmr_kill, profile, 20u);
    check(rewind_res.fire_valid && rewind_res.target_hit, "Lag compensation rewinds and hits moving target");
    check(lc_server.get_peer(20u)->authoritative_state.position.x == present_pos_20.x, "Target present position strictly restored after rewind");

    // Clamp excessive rewind (> 200 ms = 12 ticks)
    HitboxHistorySample clamped{};
    const bool sampled = lc_history.sample_at_tick(20u, 0u, 22u, clamped);
    check(sampled && clamped.tick == 10u, "Rewind window clamped to 12 ticks (200 ms)");

    // --- MatchRoomManager (Multi-room / Map isolation) ---
    MatchRoomManager mgr;
    check(!mgr.create_room("bad_room", "../secret", 16u), "Rejects path traversal in map name");
    check(mgr.create_room("alpha", "test_arena", 2u), "Creates room alpha");
    check(mgr.create_room("beta", "test_arena", 2u), "Creates room beta");
    check(mgr.room_count() == 2u, "Two isolated rooms active");
    check(mgr.join_room("alpha", 101u, {0.0f, 0.0f, 10.0f}), "Peer 101 joins alpha");
    check(mgr.join_room("beta", 202u, {0.0f, 0.0f, 10.0f}), "Peer 202 joins beta");
    check(mgr.find_peer_room(101u)->room_id == "alpha", "Peer 101 isolated in alpha");
    check(mgr.find_peer_room(202u)->room_id == "beta", "Peer 202 isolated in beta");
    check(mgr.get_room("alpha")->authority.get_peer(202u) == nullptr, "Alpha cannot see beta peers");
    mgr.leave_room(101u);
    check(mgr.find_peer_room(101u) == nullptr, "Peer 101 removed cleanly");

    // --- Map Collision Checksum Handshake ---
    const std::uint64_t arena_cksum = parse_checksum_hex_u64("0123456789abcdef");
    check(mgr.set_room_map_checksum("alpha", arena_cksum, 1u), "Set room alpha checksum");

    MapHandshakePacket hs_pkt{};
    hs_pkt.protocol_version = kProtocolVersion;
    hs_pkt.collision_checksum = arena_cksum;
    hs_pkt.map_version = 1u;
    hs_pkt.set_map_name("test_arena");

    const auto hs_accept = mgr.validate_peer_handshake("alpha", hs_pkt);
    check(hs_accept.accepted && hs_accept.reason == HandshakeRejectReason::Accepted, "Room accepts matching map checksum");

    MapHandshakePacket hs_wrong = hs_pkt;
    hs_wrong.collision_checksum = 0xfedcba9876543210ULL;
    const auto hs_reject = mgr.validate_peer_handshake("alpha", hs_wrong);
    check(!hs_reject.accepted && hs_reject.reason == HandshakeRejectReason::CollisionChecksumMismatch, "Room rejects wrong map checksum");
    check(!hs_reject.message.empty(), "Reject message is explicit");

    check(mgr.join_room("alpha", 301u, {0.0f, 0.0f, 10.0f}), "Fill room alpha slot 1");
    check(mgr.join_room("alpha", 302u, {2.0f, 0.0f, 10.0f}), "Fill room alpha slot 2");
    const auto hs_full = mgr.validate_peer_handshake("alpha", hs_pkt);
    check(!hs_full.accepted && hs_full.reason == HandshakeRejectReason::RoomFull, "Room rejects valid handshake when full");

    // --- Tactical Bot FSM & Dynamic Hearing ---
    BotConfig bot_cfg{};
    const float r_crouch = compute_dynamic_hearing_radius(SoundStimulusType::FootstepCrouch, BotFsmState::PatrolObjective, bot_cfg);
    const float r_walk = compute_dynamic_hearing_radius(SoundStimulusType::FootstepWalk, BotFsmState::PatrolObjective, bot_cfg);
    const float r_sprint = compute_dynamic_hearing_radius(SoundStimulusType::FootstepSprint, BotFsmState::PatrolObjective, bot_cfg);
    const float r_shot = compute_dynamic_hearing_radius(SoundStimulusType::GunshotLoud, BotFsmState::PatrolObjective, bot_cfg);
    const float r_shot_alert = compute_dynamic_hearing_radius(SoundStimulusType::GunshotLoud, BotFsmState::AlertInvestigate, bot_cfg);
    check(r_crouch < r_walk && r_walk < r_sprint && r_sprint < r_shot, "Dynamic hearing radii ordered properly");
    check(r_shot_alert > r_shot, "Alert state amplifies dynamic hearing radius");

    // Patrol -> advances waypoints
    TacticalBotFsm rifle_bot(kBotEntityIdBase + 1u, BotArchetype::TacticalRifle, 100.0f, bot_cfg);
    rifle_bot.set_patrol_waypoints({{0.0f, 0.0f, 0.0f}, {10.0f, 0.0f, 0.0f}});
    BotPerceptionInput empty_p{};
    auto patrol_act = rifle_bot.step(kFixedDelta, 1u, {0.0f, 0.0f, 0.0f}, 0.0f, empty_p);
    check(rifle_bot.state() == BotFsmState::PatrolObjective, "Starts in PatrolObjective");
    check(patrol_act.move_target.x > 5.0f, "Advances to next patrol waypoint on arrival");
    check(patrol_act.synthetic_state.entity_kind == EntityKind::TacticalBot, "Synthetic kind is TacticalBot");

    // Sound stimulus -> AlertInvestigate -> timeout back to PatrolObjective
    BotPerceptionInput sound_p{};
    sound_p.has_sound = true;
    sound_p.loudest_sound = {{15.0f, 0.0f, 0.0f}, SoundStimulusType::GunshotLoud, 1u};
    auto alert_act = rifle_bot.step(kFixedDelta, 2u, {0.0f, 0.0f, 0.0f}, 0.0f, sound_p);
    check(rifle_bot.state() == BotFsmState::AlertInvestigate, "Gunshot triggers AlertInvestigate");
    check(alert_act.synthetic_state.anim_state == EntityAnimState::AlertMove, "Alert anim state emitted");
    for (int i = 0; i < 360; ++i) {
        (void)rifle_bot.step(kFixedDelta, static_cast<std::uint32_t>(3 + i), {0.0f, 0.0f, 0.0f}, 0.0f, empty_p);
    }
    check(rifle_bot.state() == BotFsmState::PatrolObjective, "Alert timeout reverts to PatrolObjective");

    // LOS -> Combat -> burst fire + pause
    BotPerceptionInput los_p{};
    los_p.has_target_los = true;
    los_p.target_entity_id = 1u;
    los_p.target_position = {0.0f, 0.0f, -15.0f};
    auto engage_act = rifle_bot.step(kFixedDelta, 400u, {0.0f, 0.0f, 0.0f}, 0.0f, los_p);
    (void)engage_act;
    check(rifle_bot.state() == BotFsmState::Combat, "LOS triggers Combat state");
    int shots_fired = 0;
    for (int i = 0; i < 40; ++i) {
        auto act = rifle_bot.step(kFixedDelta, static_cast<std::uint32_t>(401 + i), {0.0f, 0.0f, 0.0f}, 0.0f, los_p);
        if (act.fire_shot) {
            ++shots_fired;
            check(act.synthetic_state.anim_state == EntityAnimState::Firing, "Firing anim state set when shooting");
        }
    }
    check(shots_fired >= 3 && shots_fired <= 5, "Burst fire emits controlled burst (3-5 shots) then pauses");

    // Cover evaluation selects unoccupied cover blocking threat LOS
    std::vector<CoverCandidate> covers = {
        {{1.0f, 0.0f, -2.0f}, {0.0f, 0.0f, 1.0f}, false, false}, // Exposed
        {{2.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, true, true},    // Occupied
        {{4.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f}, true, false},   // Valid & free
    };
    check(evaluate_best_cover({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -15.0f}, covers, bot_cfg) == 2, "Cover evaluation selects free LOS-blocking cover");

    // Low HP triggers SeekCover -> CrouchCover upon arrival
    rifle_bot.apply_damage(65.0f); // HP drops to 35 (< 45% threshold)
    BotPerceptionInput cover_p = los_p;
    cover_p.cover_candidates = covers;
    auto seek_act = rifle_bot.step(kFixedDelta, 500u, {0.0f, 0.0f, 0.0f}, 0.0f, cover_p);
    check(rifle_bot.state() == BotFsmState::SeekCover, "Low HP transitions to SeekCover");
    check(std::fabs(seek_act.move_target.x - 4.0f) < 0.05f, "Targets best evaluated cover point");

    BotPerceptionInput behind_cover_p{};
    behind_cover_p.has_target_los = false;
    auto crouched_act = rifle_bot.step(kFixedDelta, 501u, {4.0f, 0.0f, 1.0f}, 0.0f, behind_cover_p);
    check(crouched_act.desired_stance == PlayerStance::Crouching, "Crouches behind cover on arrival");
    check(crouched_act.synthetic_state.anim_state == EntityAnimState::CrouchCover, "Emits CrouchCover anim state");

    // --- Melee / Zombie Swarm Anti-Stacking ---
    const Vec3 target_pos{0.0f, 0.0f, 0.0f};
    const std::vector<Vec3> clustered_bots = {{0.2f, 0.0f, 6.0f}, {-0.2f, 0.0f, 6.0f}, {0.0f, 0.0f, 6.2f}, {0.0f, 0.0f, 5.8f}};
    const Vec3 g0 = compute_swarm_chase_target(0u, clustered_bots[0], target_pos, {clustered_bots[1], clustered_bots[2], clustered_bots[3]}, bot_cfg);
    const Vec3 g1 = compute_swarm_chase_target(1u, clustered_bots[1], target_pos, {clustered_bots[0], clustered_bots[2], clustered_bots[3]}, bot_cfg);
    const Vec3 g2 = compute_swarm_chase_target(2u, clustered_bots[2], target_pos, {clustered_bots[0], clustered_bots[1], clustered_bots[3]}, bot_cfg);
    const float sep01 = std::sqrt((g0.x - g1.x) * (g0.x - g1.x) + (g0.z - g1.z) * (g0.z - g1.z));
    const float sep12 = std::sqrt((g1.x - g2.x) * (g1.x - g2.x) + (g1.z - g2.z) * (g1.z - g2.z));
    check(sep01 > 1.0f && sep12 > 1.0f, "Zombie swarm goals separated to prevent stacking");

    TacticalBotFsm zombie(kBotEntityIdBase + 50u, BotArchetype::MeleeZombie, 90.0f, bot_cfg);
    BotPerceptionInput z_los{};
    z_los.has_target_los = true;
    z_los.target_entity_id = 1u;
    z_los.target_position = {0.0f, 0.0f, 1.0f};
    (void)zombie.step(kFixedDelta, 1u, {0.0f, 0.0f, 0.0f}, 0.0f, z_los);
    check(zombie.state() == BotFsmState::MeleeSwarm, "Zombie enters MeleeSwarm on LOS");
    auto z_atk = zombie.step(kFixedDelta, 2u, {0.0f, 0.0f, 0.0f}, 0.0f, z_los);
    check(z_atk.perform_melee_attack && z_atk.melee_target_id == 1u, "Zombie performs melee attack in range");
    auto z_cd = zombie.step(kFixedDelta, 3u, {0.0f, 0.0f, 0.0f}, 0.0f, z_los);
    check(!z_cd.perform_melee_attack, "Zombie melee attack gated by cooldown");

    // --- WaveDirector Progression & Archetype Escalation ---
    WaveConfig wcfg{};
    wcfg.intermission_sec = 2.0f;
    wcfg.spawn_interval_sec = 0.5f;
    wcfg.max_concurrent_bots = 3u;
    wcfg.base_bots_per_wave = 4u;
    wcfg.bots_per_wave_increment = 2u;
    wcfg.enable_melee_zombies = true;
    WaveDirector wd(wcfg);
    wd.start();
    check(wd.phase() == WavePhase::Intermission, "WaveDirector starts in Intermission");
    check(wd.step(1.0f, 1u).empty(), "No spawns during intermission");
    auto w1_initial = wd.step(1.5f, 1u);
    check(wd.phase() == WavePhase::Active && wd.wave_number() == 1u, "Wave 1 activates after intermission");
    check(w1_initial.size() == 1u && wd.active_bot_count() == 1u, "First bot spawns immediately");

    std::vector<std::uint32_t> w1_ids = {w1_initial[0].bot_entity_id};
    for (int i = 0; i < 6; ++i) {
        auto s = wd.step(0.5f, 1u);
        for (const auto& req : s) {
            w1_ids.push_back(req.bot_entity_id);
        }
    }
    check(wd.active_bot_count() == 3u, "Respects max_concurrent_bots cap");

    // Kill wave 1 bots and collect remaining spawn
    for (std::uint32_t id : w1_ids) {
        wd.on_bot_killed(id);
    }
    auto w1_last = wd.step(0.5f, 1u);
    check(w1_last.size() == 1u, "Spawns 4th wave 1 bot after slot frees up");
    wd.on_bot_killed(w1_last[0].bot_entity_id);
    check(wd.phase() == WavePhase::Intermission, "Wave 1 clear returns to Intermission");

    // Advance into wave 2 and verify MeleeZombie spawns
    bool saw_zombie = false;
    auto w2_start = wd.step(2.1f, 1u);
    check(wd.wave_number() == 2u && wd.phase() == WavePhase::Active, "Wave 2 begins after intermission");
    for (const auto& r : w2_start) {
        if (r.archetype == BotArchetype::MeleeZombie) {
            saw_zombie = true;
        }
    }
    for (int i = 0; i < 6; ++i) {
        for (const auto& r : wd.step(0.6f, 1u)) {
            if (r.archetype == BotArchetype::MeleeZombie) {
                saw_zombie = true;
            }
        }
    }
    check(saw_zombie, "Wave 2 introduces MeleeZombie archetype");

    // --- BOCW Multiplayer: 150 HP, TDM / Domination / Hardpoint, Scorestreaks, Radar ---
    // 1. TDM: 150 HP + regen after 5s + persistent score across deaths + suppressor radar ping
    MpMatchManager tdm(MpGameModeType::TeamDeathmatch);
    tdm.register_player(1u, TeamId::Alpha);
    tdm.register_player(2u, TeamId::Bravo);
    check(std::fabs(tdm.get_player(1u)->hp - 150.0f) < 0.01f, "MP player spawns with 150 HP");

    std::unordered_map<std::uint32_t, Vec3> tdm_pos = {{1u, {0.0f, 0.0f, 0.0f}}, {2u, {10.0f, 0.0f, 0.0f}}};
    tdm.on_player_damaged(1u, 60.0f);
    check(std::fabs(tdm.get_player(1u)->hp - 90.0f) < 0.01f, "Damage reduces 150 HP pool");
    tdm.step(4.0f, tdm_pos);
    check(std::fabs(tdm.get_player(1u)->hp - 90.0f) < 0.01f, "No regen before 5s delay");
    tdm.step(2.0f, tdm_pos);
    check(tdm.get_player(1u)->hp > 90.0f, "Health regenerates after 5s delay");

    tdm.on_player_killed(1u, 2u);
    tdm.on_player_killed(1u, 2u);
    const std::uint32_t score_before_death = tdm.get_player(1u)->persistent_score;
    check(score_before_death == 150u, "Killstreak awards escalating score (50 + 100)");
    check(tdm.team_score(TeamId::Alpha) == 2u, "TDM kills increment team score");
    tdm.on_player_killed(2u, 1u);
    check(tdm.get_player(1u)->current_killstreak == 0u, "Death resets killstreak multiplier");
    check(tdm.get_player(1u)->persistent_score == score_before_death, "BOCW persistent score survives death");

    // Unsuppressed vs suppressed gunfire mini-map ping
    tdm.on_player_respawned(2u);
    tdm.on_player_fired(2u, {10.0f, 0.0f, 0.0f});
    auto radar_loud = tdm.build_minimap_blips_for_team(TeamId::Alpha, tdm_pos);
    bool saw_enemy_ping = false;
    for (const auto& b : radar_loud.blips) {
        if (!b.is_friendly && b.is_gunfire_ping) {
            saw_enemy_ping = true;
        }
    }
    check(saw_enemy_ping, "Unsuppressed shot creates enemy mini-map ping");

    MpMatchManager stealth_tdm(MpGameModeType::TeamDeathmatch);
    stealth_tdm.register_player(1u, TeamId::Alpha);
    stealth_tdm.register_player(2u, TeamId::Bravo);
    (void)stealth_tdm.set_player_loadout(2u, GunsmithLoadout::make_stealth_preset());
    stealth_tdm.on_player_fired(2u, {10.0f, 0.0f, 0.0f});
    check(stealth_tdm.radar_pings().empty(), "Gunsmith suppressor hides gunfire radar ping");

    // 2. Domination: capture in 5s (+200 score), contested stalls capture, scores tick
    MpMatchManager dom(MpGameModeType::Domination);
    dom.set_objectives({
        {"A", {0.0f, 0.0f, 0.0f}, 4.5f},
        {"B", {20.0f, 0.0f, 0.0f}, 4.5f},
        {"C", {-20.0f, 0.0f, 0.0f}, 4.5f},
    });
    dom.register_player(1u, TeamId::Alpha);
    dom.register_player(2u, TeamId::Bravo);
    std::unordered_map<std::uint32_t, Vec3> dom_pos = {{1u, {0.0f, 0.0f, 0.0f}}, {2u, {15.0f, 0.0f, 0.0f}}};
    dom.step(5.1f, dom_pos);
    check(dom.objectives()[0].owner == TeamId::Alpha, "Domination Flag A captured by Alpha in 5s");
    check(dom.get_player(1u)->persistent_score >= 200u, "Flag capture awards +200 persistent score");
    check(dom.team_score(TeamId::Alpha) >= 1u, "Owned flag ticks Domination team score");

    // Contested check on Flag B
    dom_pos[1u] = {20.0f, 0.0f, 0.0f};
    dom_pos[2u] = {21.0f, 0.0f, 0.0f};
    dom.step(2.0f, dom_pos);
    check(dom.objectives()[1].contested && dom.objectives()[1].capture_progress == 0.0f, "Contested Domination flag stalls capture");

    // 3. Hardpoint: +1 pt/s & 60s rotation
    MpMatchManager hp_mode(MpGameModeType::Hardpoint);
    hp_mode.set_objectives({
        {"A", {0.0f, 0.0f, 0.0f}, 4.5f},
        {"B", {20.0f, 0.0f, 0.0f}, 4.5f},
    });
    hp_mode.register_player(1u, TeamId::Alpha);
    std::unordered_map<std::uint32_t, Vec3> hp_pos = {{1u, {0.0f, 0.0f, 0.0f}}};
    hp_mode.step(3.0f, hp_pos);
    check(hp_mode.team_score(TeamId::Alpha) == 3u, "Hardpoint awards +1 pt/sec");
    hp_mode.step(58.0f, hp_pos);
    check(hp_mode.active_hardpoint_index() == 1u, "Hardpoint rotates after 60s");

    // 4. Persistent Scorestreaks: Spy Plane, Counter-Spy Plane jamming, Artillery AoE
    MpMatchManager streak_m(MpGameModeType::TeamDeathmatch);
    streak_m.register_player(1u, TeamId::Alpha);
    streak_m.register_player(2u, TeamId::Bravo);
    // Grant enough persistent score via kills to unlock all 3 streaks (>= 2400)
    for (int i = 0; i < 12; ++i) {
        streak_m.on_player_killed(1u, 2u);
    }
    check(streak_m.can_activate_scorestreak(1u, ScorestreakType::SpyPlane), "Spy Plane unlocked");
    std::unordered_map<std::uint32_t, Vec3> st_pos = {{1u, {0.0f, 0.0f, 0.0f}}, {2u, {4.0f, 0.0f, 0.0f}}};
    streak_m.on_player_respawned(2u);
    (void)streak_m.activate_scorestreak(1u, ScorestreakType::SpyPlane, {0.0f, 0.0f, 0.0f}, st_pos);
    check(streak_m.build_minimap_blips_for_team(TeamId::Alpha, st_pos).spy_plane_active, "Spy Plane active on Alpha minimap");
    check(!streak_m.can_activate_scorestreak(1u, ScorestreakType::SpyPlane), "Spy Plane enters cooldown");

    (void)streak_m.activate_scorestreak(1u, ScorestreakType::CounterSpyPlane, {0.0f, 0.0f, 0.0f}, st_pos);
    check(streak_m.build_minimap_blips_for_team(TeamId::Bravo, st_pos).jammed, "Counter-Spy Plane jams enemy minimap");

    const auto art_hits = streak_m.activate_scorestreak(1u, ScorestreakType::ArtilleryStrike, {3.0f, 0.0f, 0.0f}, st_pos);
    check(art_hits.size() == 1u && art_hits[0].target_peer_id == 2u && art_hits[0].damage > 100.0f, "Artillery Strike deals AoE damage within 7.5m");

    if (g_failures > 0) {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }

    std::cout << "[PASS] All eod_server_tests passed.\n";
    return 0;
}
