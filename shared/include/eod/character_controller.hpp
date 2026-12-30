#pragma once

#include "eod/math_types.hpp"
#include "eod/movement_profile.hpp"
#include "eod/net_packets.hpp"

#include <cstdint>

namespace eod {

// Environment probe results supplied identically by Godot/Jolt raycasts on client and server.
struct CharacterEnvQuery {
    bool is_grounded{true};
    Vec3 floor_normal{0.0f, 1.0f, 0.0f};
    float floor_y{0.0f};

    // True when Jolt Physics move_and_slide() resolves world collisions externally.
    // False for pure analytical/headless unit-test stepping using floor_y.
    bool use_external_collision{false};

    // Overhead clearance check to prevent capsule penetration into ceilings when standing up.
    bool ceiling_blocked{false};
    float max_available_height{1.80f};

    // Dual frontal raycast probes for automatic Mantle / Vault.
    bool lower_ray_hit{false};
    Vec3 lower_ray_point{};
    Vec3 lower_ray_normal{0.0f, 0.0f, 1.0f};
    bool upper_ray_hit{false};

    // Optional downward probe confirming the obstacle top surface.
    bool has_ledge_top{false};
    float ledge_top_y{0.0f};
    bool ledge_is_thin_vault{false};
};

// Full deterministic kinematic state of the FPS character controller.
struct CharacterKinematicsState {
    PlayerStateSnapshot snapshot{};
    MovementState movement_state{MovementState::Idle};

    float current_capsule_height{1.80f};
    float current_eye_height{1.62f};

    float coyote_timer{0.0f};
    float jump_buffer_timer{0.0f};
    float tactical_sprint_stamina{3.5f};

    float slide_timer{0.0f};
    float slide_cooldown_timer{0.0f};
    Vec3 slide_direction{0.0f, 0.0f, -1.0f};
    float slide_entry_speed{0.0f};

    float mantle_timer{0.0f};
    float mantle_duration{0.0f};
    Vec3 mantle_start_pos{};
    Vec3 mantle_target_pos{};

    bool prev_jump_pressed{false};
    bool prev_crouch_pressed{false};
    bool was_grounded{true};
};

// Edge-triggered events emitted by each simulation step for client audio/viewmodel and server logs.
struct CharacterStepEvents {
    bool state_changed{false};
    MovementState previous_state{MovementState::Idle};
    MovementState new_state{MovementState::Idle};

    bool landed{false};
    float landing_impact_speed{0.0f};

    bool slide_started{false};
    Vec3 slide_direction{};
    float slide_initial_speed{0.0f};

    bool mantle_started{false};
    bool jumped{false};
};

struct CharacterStepResult {
    CharacterKinematicsState next_state{};
    CharacterStepEvents events{};
    // True during Mantle/Vault when the caller must place CharacterBody3D at next_state.snapshot.position.
    bool override_position{false};
};

enum class CharacterRejectReason : std::uint8_t {
    None = 0,
    NonFiniteInput = 1,
    InvalidDelta = 2,
    DeadPlayerAction = 3,
    SpeedExceeded = 4,
    PositionMismatch = 5,
};

struct CharacterValidationResult {
    bool valid{false};
    CharacterRejectReason reason{CharacterRejectReason::None};
    CharacterKinematicsState authoritative_state{};
    CharacterStepEvents events{};
    float position_error_m{0.0f};
    float speed_mps{0.0f};
};

// Initializes a grounded standing character state at spawn_pos.
CharacterKinematicsState make_initial_character_state(
    const Vec3& spawn_pos,
    const MovementProfileData& profile
) noexcept;

// Evaluates the deterministic slide speed decay curve for progress in [0, 1].
float evaluate_slide_speed(
    float progress_01,
    float initial_speed,
    const MovementProfileData& profile
) noexcept;

// Checks the two frontal raycasts to decide if automatic Mantle or Vault should trigger.
bool can_trigger_mantle(
    const CharacterKinematicsState& state,
    const InputFrame& input,
    const CharacterEnvQuery& env,
    const MovementProfileData& profile,
    Vec3& out_target_pos,
    bool& out_is_vault
) noexcept;

// Advances the character controller by one deterministic fixed tick (shared by Client and Server).
CharacterStepResult step_character_controller(
    const CharacterKinematicsState& current,
    const InputFrame& input,
    const CharacterEnvQuery& env,
    const MovementProfileData& profile
) noexcept;

// Validates a client-claimed snapshot against the exact same step_character_controller() logic.
CharacterValidationResult validate_character_step(
    const CharacterKinematicsState& prev_state,
    const PlayerStateSnapshot& claimed_next_snapshot,
    const InputFrame& input,
    const CharacterEnvQuery& env,
    const MovementProfileData& profile
) noexcept;

} // namespace eod
