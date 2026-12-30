#include "client_prediction.hpp"
#include "frame_pacing_profiler.hpp"
#include "positional_audio_math.hpp"
#include "procedural_viewmodel.hpp"
#include "remote_interpolator.hpp"

#include <algorithm>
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
    using namespace eod::client;

    const MovementProfileData profile = MovementProfileData::make_tactical_default();
    PlayerStateSnapshot initial{};
    initial.tick = 0u;
    initial.position = {0.0f, 0.0f, 0.0f};
    initial.flags = PlayerStateFlag::kGrounded | PlayerStateFlag::kAlive;

    ClientPredictionBuffer pred;
    pred.reset(initial);

    PlayerStateSnapshot server_state = initial;
    PlayerStateSnapshot ack_state{};
    constexpr std::uint32_t kTotalTicks = 10u;
    constexpr std::uint32_t kAckTick = 5u;

    for (std::uint32_t t = 1u; t <= kTotalTicks; ++t) {
        InputFrame in{};
        in.sequence_id = t;
        in.delta = kFixedDelta;
        in.move_axis = {0.0f, 1.0f};
        in.buttons = InputButton::kSprint;

        (void)pred.predict_step(in, profile, 0.0f);
        if (t <= kAckTick) {
            server_state = simulate_movement_step(server_state, in, profile, server_state.is_grounded(), 0.0f);
            if (t == kAckTick) {
                ack_state = server_state;
            }
        }
    }

    check(pred.pending_count() == kTotalTicks, "All predicted frames buffered");

    // Matching server ack should produce zero correction.
    const bool corrected_exact = pred.reconcile(kAckTick, ack_state, profile, 0.0f);
    check(!corrected_exact, "No correction needed when client matches server");
    check(pred.pending_count() == (kTotalTicks - kAckTick), "Acked frames pruned");

    // Forced desync on tick 6 should trigger rewind + replay of ticks 7..10.
    PlayerStateSnapshot pushed_ack = pred.current_state();
    pushed_ack.position.x += 2.0f;
    const bool corrected_desync = pred.reconcile(kTotalTicks, pushed_ack, profile, 0.0f);
    check(corrected_desync, "Reconciliation corrects significant drift");
    check(std::fabs(pred.current_state().position.x - pushed_ack.position.x) < 1e-5f, "State snapped to authoritative position");

    // Full CharacterPredictionBuffer test (TacticalSprint + Slide + reconciliation)
    CharacterPredictionBuffer char_pred;
    CharacterKinematicsState c_init = make_initial_character_state({0.0f, 0.0f, 0.0f}, profile);
    char_pred.reset(c_init);
    CharacterEnvQuery env{};
    env.is_grounded = true;
    env.floor_y = 0.0f;

    CharacterKinematicsState auth = c_init;
    for (std::uint32_t t = 1u; t <= 25u; ++t) {
        InputFrame cin{};
        cin.sequence_id = t;
        cin.delta = kFixedDelta;
        cin.move_axis = {0.0f, 1.0f};
        cin.buttons = (t < 22u) ? InputButton::kTacticalSprint : InputButton::kCrouch;
        const auto step = char_pred.predict_step(cin, env, profile);
        if (t <= 15u) {
            auth = step_character_controller(auth, cin, env, profile).next_state;
        }
        if (t == 22u) {
            check(step.events.slide_started, "Prediction emits slide_started on crouch from TacticalSprint");
        }
    }
    const bool char_corr_ok = char_pred.reconcile(15u, auth, profile);
    check(!char_corr_ok, "CharacterPredictionBuffer matches server exactly");
    check(char_pred.pending_count() == 10u, "CharacterPredictionBuffer retains unacked frames");

    // --- ProceduralViewmodelSolver tests ---
    ProceduralViewmodelConfig vm_cfg = ProceduralViewmodelConfig::make_default();
    check(vm_cfg.world_fov_hip >= 90.0f && vm_cfg.world_fov_hip <= 105.0f, "World FOV hip in 90-105 range");
    check(vm_cfg.viewmodel_fov_hip >= 65.0f && vm_cfg.viewmodel_fov_hip <= 75.0f, "Viewmodel FOV hip in 65-75 range");

    // 1. Frame-rate stability (60 FPS vs 240 FPS vs dt spike)
    ProceduralViewmodelSolver s60(vm_cfg);
    ProceduralViewmodelSolver s240(vm_cfg);
    ProceduralViewmodelOutput out60{};
    ProceduralViewmodelOutput out240{};
    for (int i = 0; i < 60; ++i) {
        out60 = s60.update({1.0f / 60.0f, MovementState::Idle, 0.0f, true, {}, 0.0f});
    }
    for (int i = 0; i < 240; ++i) {
        out240 = s240.update({1.0f / 240.0f, MovementState::Idle, 0.0f, true, {}, 0.0f});
    }
    check(out60.weapon_local_pos.is_finite() && out240.weapon_local_pos.is_finite(), "Spring solver finite at 60/240 FPS");
    check(std::fabs(out60.ads_alpha - out240.ads_alpha) < 0.02f, "ADS spring consistent across 60 vs 240 FPS");
    check(std::fabs(out60.world_fov - vm_cfg.world_fov_ads) < 0.5f, "World FOV converges to ADS target");
    check(std::fabs(out60.viewmodel_fov - vm_cfg.viewmodel_fov_ads) < 0.5f, "Viewmodel FOV converges to ADS target");
    check((out60.weapon_local_pos - vm_cfg.ads_position).length() < 0.02f, "Weapon position converges to ADS");

    // dt spike stability
    const auto spike_out = s60.update({0.5f, MovementState::Idle, 0.0f, true, {0.2f, -0.2f}, 1.0f});
    check(spike_out.weapon_local_pos.is_finite() && spike_out.head_offset_rot.is_finite(), "Solver survives dt spike");

    // 2. Weapon sway response over continuous look motion, ADS attenuation, and return to rest
    ProceduralViewmodelSolver hip_sway(vm_cfg);
    ProceduralViewmodelSolver ads_sway(vm_cfg);
    for (int i = 0; i < 120; ++i) {
        (void)ads_sway.update({1.0f / 120.0f, MovementState::Idle, 0.0f, true, {}, 0.0f});
    }
    ProceduralViewmodelOutput hip_turn{};
    ProceduralViewmodelOutput ads_turn{};
    for (int i = 0; i < 8; ++i) {
        hip_turn = hip_sway.update({1.0f / 60.0f, MovementState::Idle, 0.0f, false, {0.08f, 0.04f}, 0.0f});
        ads_turn = ads_sway.update({1.0f / 60.0f, MovementState::Idle, 0.0f, true, {0.08f, 0.04f}, 0.0f});
    }
    const float hip_dx = std::fabs(hip_turn.weapon_local_pos.x - vm_cfg.hip_position.x);
    const float ads_dx = std::fabs(ads_turn.weapon_local_pos.x - vm_cfg.ads_position.x);
    check(hip_dx > 0.005f, "Hipfire sway responds to look_delta");
    check(ads_dx < hip_dx * 0.35f, "ADS significantly attenuates weapon sway");
    for (int i = 0; i < 120; ++i) {
        hip_turn = hip_sway.update({1.0f / 60.0f, MovementState::Idle, 0.0f, false, {}, 0.0f});
    }
    check(std::fabs(hip_turn.weapon_local_pos.x - vm_cfg.hip_position.x) < 0.003f, "Sway settles smoothly back to rest");

    // 3. Head/weapon bobbing amplitude: Sprint > Walk > Idle & Slide roll
    ProceduralViewmodelSolver bob_walk(vm_cfg);
    ProceduralViewmodelSolver bob_sprint(vm_cfg);
    ProceduralViewmodelSolver slide_solver(vm_cfg);
    float max_walk_y = 0.0f;
    float max_sprint_y = 0.0f;
    ProceduralViewmodelOutput slide_out{};
    for (int i = 0; i < 90; ++i) {
        const auto ow = bob_walk.update({1.0f / 60.0f, MovementState::Walk, 4.8f, false, {}, 0.0f});
        const auto os = bob_sprint.update({1.0f / 60.0f, MovementState::Sprint, 7.2f, false, {}, 0.0f});
        slide_out = slide_solver.update({1.0f / 60.0f, MovementState::Slide, 7.5f, false, {}, 0.0f});
        max_walk_y = std::max(max_walk_y, std::fabs(ow.head_offset_pos.y));
        max_sprint_y = std::max(max_sprint_y, std::fabs(os.head_offset_pos.y));
    }
    check(max_sprint_y > max_walk_y * 1.4f, "Sprint head bob exceeds walk head bob");
    check(std::fabs(slide_out.head_offset_rot.z) > 0.05f, "Slide induces head Dutch roll");
    check(std::fabs(slide_out.weapon_local_rot.z) > 0.15f, "Slide cants weapon viewmodel");

    // 4. Visual recoil kickback (+Z), pitch, roll, and recovery
    ProceduralViewmodelSolver rec(vm_cfg);
    const auto pre_rec = rec.update({1.0f / 144.0f, MovementState::Idle, 0.0f, false, {}, 0.0f});
    rec.apply_recoil(0.05f, 0.025f, 0.006f, 0.02f);
    const auto peak_rec = rec.update({1.0f / 144.0f, MovementState::Idle, 0.0f, false, {}, 0.0f});
    check(peak_rec.weapon_local_pos.z > pre_rec.weapon_local_pos.z + 0.002f, "Recoil kicks weapon back on +Z");
    check(peak_rec.weapon_local_rot.x > pre_rec.weapon_local_rot.x + 0.001f, "Recoil applies upward pitch");
    ProceduralViewmodelOutput settled_rec = peak_rec;
    for (int i = 0; i < 180; ++i) {
        settled_rec = rec.update({1.0f / 144.0f, MovementState::Idle, 0.0f, false, {}, 0.0f});
    }
    check(std::fabs(settled_rec.weapon_local_pos.z - vm_cfg.hip_position.z) < 0.005f, "Recoil recovers smoothly to hip Z");

    // 5. CameraRecoilPatternTracker: deterministic burst climb, recovery, and manual compensation
    const WeaponDataConfig rifle = WeaponDataConfig::make_assault_rifle();
    CameraRecoilPatternTracker tracker;
    for (int i = 0; i < 6; ++i) {
        tracker.apply_shot(rifle, 1.0f);
        (void)tracker.update(0.09f, rifle.recoil_recovery_speed);
    }
    const Vec2 burst_peak = tracker.offset();
    check(burst_peak.y > 0.03f, "Burst recoil climbs upward in pitch");
    check(std::fabs(burst_peak.x) > 0.001f, "Burst recoil introduces yaw pattern");

    // Manual downward pull reduces recoil target immediately
    tracker.apply_manual_mouse_compensation(0.0f, -0.02f);
    check(tracker.offset().y < burst_peak.y, "Manual mouse pull reduces camera recoil offset");

    // Smooth recovery brings offset back to zero after firing stops
    for (int i = 0; i < 120; ++i) {
        (void)tracker.update(1.0f / 60.0f, rifle.recoil_recovery_speed);
    }
    check(std::fabs(tracker.offset().y) < 0.002f && std::fabs(tracker.offset().x) < 0.002f, "Camera recoil recovers cleanly to zero");

    // 6. Camera damage flinch & suppression decay
    ProceduralViewmodelSolver flinch_solver(vm_cfg);
    flinch_solver.apply_damage_flinch({0.8f, 0.0f, -0.6f}, 45.0f, true);
    const auto flinch_peak = flinch_solver.update({1.0f / 60.0f, MovementState::Idle, 0.0f, false, {}, 0.0f});
    check(flinch_peak.suppression_level > 0.2f, "Damage triggers suppression level");
    check(flinch_peak.head_offset_rot.length() > 0.005f, "Damage flinch kicks camera rotation");
    ProceduralViewmodelOutput flinch_settled = flinch_peak;
    for (int i = 0; i < 120; ++i) {
        flinch_settled = flinch_solver.update({1.0f / 60.0f, MovementState::Idle, 0.0f, false, {}, 0.0f});
    }
    check(flinch_settled.suppression_level == 0.0f, "Suppression decays cleanly to zero");
    check(flinch_settled.head_offset_rot.length() < 0.002f, "Flinch settles cleanly back to neutral");

    // 7. Circular InputFrame buffer wraparound (>128 ticks) + deterministic replay reconciliation
    ClientPredictionBuffer ring_buf;
    PlayerStateSnapshot ring_init{};
    ring_init.flags = PlayerStateFlag::kGrounded | PlayerStateFlag::kAlive;
    ring_buf.reset(ring_init);

    PlayerStateSnapshot server_truth = ring_init;
    PlayerStateSnapshot truth_at_150{};
    for (std::uint32_t t = 1u; t <= 160u; ++t) {
        InputFrame rin{};
        rin.sequence_id = t;
        rin.delta = kFixedDelta;
        rin.move_axis = {0.0f, 1.0f};
        rin.buttons = InputButton::kSprint;
        (void)ring_buf.predict_step(rin, profile, 0.0f);
        server_truth = simulate_movement_step(server_truth, rin, profile, server_truth.is_grounded(), 0.0f);
        if (t == 150u) {
            truth_at_150 = server_truth;
        }
    }
    check(ring_buf.pending_count() == ClientPredictionBuffer::kCapacity, "Circular buffer capped at 128 without overflow");
    check(ring_buf.last_sequence_id() == 160u, "Circular buffer tracks newest sequence ID");

    // Exact ack at 150 produces zero correction and leaves 10 pending inputs (151..160)
    const bool ring_exact = ring_buf.reconcile(150u, truth_at_150, profile, 0.0f);
    check(!ring_exact && ring_buf.pending_count() == 10u, "Ring buffer prunes acked frames cleanly");

    // Force a 2m server correction at 150? Re-test with fresh buffer for replay verification.
    ClientPredictionBuffer replay_buf;
    replay_buf.reset(ring_init);
    PlayerStateSnapshot truth_at_5{};
    PlayerStateSnapshot full_truth = ring_init;
    for (std::uint32_t t = 1u; t <= 10u; ++t) {
        InputFrame rin{};
        rin.sequence_id = t;
        rin.delta = kFixedDelta;
        rin.move_axis = {0.0f, 1.0f};
        (void)replay_buf.predict_step(rin, profile, 0.0f);
        full_truth = simulate_movement_step(full_truth, rin, profile, full_truth.is_grounded(), 0.0f);
        if (t == 5u) {
            truth_at_5 = full_truth;
        }
    }
    truth_at_5.position.x += 1.5f;
    const bool did_replay = replay_buf.reconcile(5u, truth_at_5, profile, 0.0f);
    check(did_replay, "Divergence triggers reconciliation + replay");
    check(std::fabs(replay_buf.current_state().position.x - 1.5f) < 1e-4f, "Replayed X preserves server offset");
    check(std::fabs(replay_buf.current_state().position.z - full_truth.position.z) < 1e-4f, "Replayed Z matches unacked inputs");

    // 8. RemoteEntityInterpolator with 2-tick controlled delay & shortest-angle yaw wrap
    RemoteEntityInterpolator interp(2.0);
    interp.push_snapshot(10u, {0.0f, 0.0f, 0.0f}, {6.0f, 0.0f, 0.0f}, 3.0f, PlayerStance::Standing, true);
    interp.push_snapshot(12u, {2.0f, 0.0f, 0.0f}, {6.0f, 0.0f, 0.0f}, -3.0f, PlayerStance::Crouching, true);
    // Sampling at server tick 13 with 2-tick delay targets tick 11 (exact midpoint t=0.5)
    const InterpolatedRemoteState mid = interp.sample(13.0);
    check(mid.valid, "Interpolator returns valid sample");
    check(std::fabs(mid.position.x - 1.0f) < 1e-4f, "Remote position interpolated accurately at 2-tick delay");
    check(std::fabs(std::fabs(mid.yaw_rad) - 3.14159265f) < 0.05f, "Remote yaw uses shortest-angle wrap across +-pi");

    // 9. Dynamic indoor/outdoor acoustic environment probing
    const AcousticRaySample indoor_rays[6] = {
        {true, 3.0f, 28.0f, true},
        {true, 5.0f, 28.0f, false},
        {true, 6.0f, 28.0f, false},
        {true, 4.5f, 28.0f, false},
        {true, 5.5f, 28.0f, false},
        {true, 3.5f, 28.0f, true},
    };
    const AcousticRaySample outdoor_rays[6] = {
        {false, 28.0f, 28.0f, true},
        {false, 28.0f, 28.0f, false},
        {false, 28.0f, 28.0f, false},
        {false, 28.0f, 28.0f, false},
        {false, 28.0f, 28.0f, false},
        {false, 28.0f, 28.0f, true},
    };
    const AcousticEnvironmentParams indoor_env = compute_acoustic_environment(indoor_rays, 6u);
    const AcousticEnvironmentParams outdoor_env = compute_acoustic_environment(outdoor_rays, 6u);
    check(indoor_env.is_indoor && !outdoor_env.is_indoor, "Acoustic classifier distinguishes indoor vs outdoor");
    check(indoor_env.reverb_wet > outdoor_env.reverb_wet, "Indoor reverb wet exceeds outdoor");
    check(indoor_env.predelay_ms < outdoor_env.predelay_ms, "Indoor predelay shorter than outdoor");

    // 10. Material-weighted wall audio occlusion
    const AudioOcclusionResult clear_occ = compute_audio_occlusion(nullptr, 0u);
    check(clear_occ.lowpass_cutoff_hz == 20000.0f && clear_occ.attenuation_db == 0.0f, "Unobstructed audio has full bandwidth");
    const AudioOcclusionHit wood_hit{SurfaceMaterial::Wood, 0.20f};
    const AudioOcclusionHit metal_hit{SurfaceMaterial::SheetMetal, 0.20f};
    const AudioOcclusionHit conc_hit{SurfaceMaterial::Concrete, 0.20f};
    const AudioOcclusionResult occ_w = compute_audio_occlusion(&wood_hit, 1u);
    const AudioOcclusionResult occ_m = compute_audio_occlusion(&metal_hit, 1u);
    const AudioOcclusionResult occ_c = compute_audio_occlusion(&conc_hit, 1u);
    check(occ_w.lowpass_cutoff_hz > occ_m.lowpass_cutoff_hz && occ_m.lowpass_cutoff_hz > occ_c.lowpass_cutoff_hz,
          "Occlusion LPF ordered Wood > SheetMetal > Concrete");
    check(occ_w.attenuation_db > occ_m.attenuation_db && occ_m.attenuation_db > occ_c.attenuation_db,
          "Occlusion attenuation ordered Wood > SheetMetal > Concrete (less negative)");

    // 11. Scalable graphics presets (Low -> Medium -> High -> Ultra)
    const GraphicsPresetSpec p_low = get_graphics_preset_spec(GraphicsQualityPreset::Low);
    const GraphicsPresetSpec p_med = get_graphics_preset_spec(GraphicsQualityPreset::Medium);
    const GraphicsPresetSpec p_high = get_graphics_preset_spec(GraphicsQualityPreset::High);
    const GraphicsPresetSpec p_ultra = get_graphics_preset_spec(GraphicsQualityPreset::Ultra);
    check(p_low.use_occlusion_culling && p_med.use_occlusion_culling && p_high.use_occlusion_culling && p_ultra.use_occlusion_culling,
          "Occlusion culling enabled across all presets");
    check(p_low.fsr_scale < p_med.fsr_scale && p_med.fsr_scale < p_high.fsr_scale && p_high.fsr_scale < p_ultra.fsr_scale,
          "FSR scale monotonically increases across presets");
    check(p_low.directional_shadow_size < p_med.directional_shadow_size &&
          p_med.directional_shadow_size < p_high.directional_shadow_size &&
          p_high.directional_shadow_size < p_ultra.directional_shadow_size,
          "Shadow atlas resolution scales across presets");
    check(p_low.vram_budget_mb < p_med.vram_budget_mb && p_med.vram_budget_mb < p_high.vram_budget_mb && p_high.vram_budget_mb < p_ultra.vram_budget_mb,
          "VRAM budget scales monotonically across presets");

    // 12. FramePacingProfiler (1% low FPS, RFC 3550 jitter, checklist evaluation)
    FramePacingProfiler prof;
    for (int i = 0; i < 100; ++i) {
        prof.push_frame_sample(1.0f / 120.0f, 1.8f, 650u, 1800.0f);
    }
    prof.push_network_rtt(24.0f);
    prof.push_network_rtt(26.0f);
    prof.push_network_rtt(22.0f);
    const ProfilingSnapshot healthy_snap = prof.compute_snapshot();
    check(healthy_snap.fps_1_percent_low > 110.0f, "Stable 120 FPS maintains >110 1% low");
    check(healthy_snap.jitter_ms > 0.0f && healthy_snap.jitter_ms < 5.0f, "RFC 3550 jitter tracks small RTT variance");
    check(prof.evaluate_checklist(4096.0f).all_passing(), "Healthy telemetry passes full checklist");

    // Inject two 25ms hitch frames (40 FPS 1% low) and high physics/VRAM/draw calls
    prof.push_frame_sample(0.025f, 9.5f, 3000u, 5200.0f);
    prof.push_frame_sample(0.025f, 9.5f, 3000u, 5200.0f);
    const ProfilingSnapshot hitch_snap = prof.compute_snapshot();
    const ProfilingChecklistReport fail_rep = prof.evaluate_checklist(4096.0f);
    check(std::fabs(hitch_snap.fps_1_percent_low - 40.0f) < 1.5f, "1% low accurately detects 25ms spikes (~40 FPS)");
    check(fail_rep.frame_pacing == ChecklistStatus::Fail, "Checklist flags failing frame pacing");
    check(fail_rep.physics_budget == ChecklistStatus::Fail, "Checklist flags failing physics budget");
    check(fail_rep.draw_calls == ChecklistStatus::Fail, "Checklist flags failing draw calls");
    check(fail_rep.vram_budget == ChecklistStatus::Fail, "Checklist flags failing VRAM budget");

    if (g_failures > 0) {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }

    std::cout << "[PASS] All eod_client_tests passed.\n";
    return 0;
}
