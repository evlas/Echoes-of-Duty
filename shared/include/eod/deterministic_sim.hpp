#pragma once

#include "eod/hitboxes.hpp"
#include "eod/math_types.hpp"
#include "eod/movement_profile.hpp"
#include "eod/net_packets.hpp"
#include "eod/weapon_data.hpp"

#include <cstdint>

namespace eod {

enum class MovementRejectReason : std::uint8_t {
  None = 0,
  NonFiniteInput = 1,
  InvalidDelta = 2,
  SpeedExceeded = 3,
  PositionMismatch = 4,
  DeadPlayerAction = 5,
};

struct MovementValidationResult {
  bool valid{false};
  MovementRejectReason reason{MovementRejectReason::None};
  PlayerStateSnapshot authoritative_state{};
  float position_error_m{0.0f};
  float speed_mps{0.0f};
};

struct BallisticState {
  Vec3 position{};
  Vec3 velocity{};
  float distance_traveled_m{0.0f};
  float age_seconds{0.0f};
  bool active{true};
};

enum class FireRejectReason : std::uint8_t {
  None = 0,
  NonFinitePacket = 1,
  ShooterDead = 2,
  FireRateExceeded = 3,
  MuzzleOffsetInvalid = 4,
  AimDirectionInvalid = 5,
};

struct FireValidationResult {
  bool valid{false};
  FireRejectReason reason{FireRejectReason::None};
  Vec3 effective_direction{};
  float effective_spread_rad{0.0f};
};

struct ShotResolutionResult {
  bool fire_valid{false};
  bool target_hit{false};
  FireRejectReason reject_reason{FireRejectReason::None};
  HitConfirmPacket hit_confirm{};
};

struct BallisticTrajectoryValidationResult {
  bool valid{false};
  bool fire_valid{false};
  FireRejectReason reject_reason{FireRejectReason::None};
  float closest_distance_m{0.0f};
  float impact_distance_m{0.0f};
  Vec3 closest_point_on_trajectory{};
};

// Returns the eye height offset (meters above feet) for a given stance.
float get_stance_eye_height(PlayerStance stance,
                            const MovementProfileData &profile) noexcept;

// Computes the deterministic horizontal target speed cap for the given input
// and stance.
float compute_max_horizontal_speed(const InputFrame &input, PlayerStance stance,
                                   const MovementProfileData &profile) noexcept;

// Executes one deterministic fixed-timestep movement step.
// Used identically by Client-Side Prediction and Server authority.
PlayerStateSnapshot
simulate_movement_step(const PlayerStateSnapshot &current_state,
                       const InputFrame &input,
                       const MovementProfileData &profile, bool is_grounded,
                       float floor_y = 0.0f) noexcept;

// Validates a claimed client transition against the deterministic server
// simulation.
MovementValidationResult
validate_movement_transition(const PlayerStateSnapshot &prev_state,
                             const PlayerStateSnapshot &claimed_next_state,
                             const InputFrame &input,
                             const MovementProfileData &profile,
                             bool was_grounded, float floor_y = 0.0f) noexcept;

// Computes weapon spread in radians based on ADS, stance, and shooter speed.
float compute_effective_spread_rad(
    const WeaponDataConfig &weapon,
    const PlayerStateSnapshot &shooter_state) noexcept;

// Computes a deterministic direction inside a circular cone using SplitMix32.
Vec3 compute_deterministic_spread_direction(const Vec3 &normalized_aim_dir,
                                            float spread_rad,
                                            std::uint32_t seed) noexcept;

// Advances a ballistic projectile by one fixed simulation step (gravity +
// quadratic drag).
BallisticState simulate_ballistic_step(const BallisticState &current,
                                       const WeaponDataConfig &weapon,
                                       float dt = kFixedDelta) noexcept;

// Validates a fire event packet against shooter state, weapon cadence, and
// muzzle proximity.
FireValidationResult
validate_fire_event(const FireEventPacket &packet,
                    const PlayerStateSnapshot &shooter_state,
                    std::uint32_t last_fire_tick, bool has_fired_before,
                    const WeaponDataConfig &weapon,
                    const MovementProfileData &profile) noexcept;

// End-to-end deterministic shot validation + ballistic trace against a target's
// stance hitboxes.
ShotResolutionResult resolve_deterministic_shot(
    const FireEventPacket &packet, const PlayerStateSnapshot &shooter_state,
    std::uint32_t last_fire_tick, bool has_fired_before,
    const WeaponDataConfig &weapon, const MovementProfileData &profile,
    std::uint32_t target_id, const PlayerStateSnapshot &target_state,
    float target_yaw_rad) noexcept;

// Validates whether a claimed impact point lies within max_hit_error_m of the
// deterministic ballistic curve.
BallisticTrajectoryValidationResult validate_ballistic_trajectory(
    const FireEventPacket &packet, const PlayerStateSnapshot &shooter_state,
    std::uint32_t last_fire_tick, bool has_fired_before,
    const WeaponDataConfig &weapon, const MovementProfileData &profile,
    const Vec3 &claimed_hit_point, float max_hit_error_m = 0.25f) noexcept;

} // namespace eod
