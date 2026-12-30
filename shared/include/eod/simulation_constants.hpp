#pragma once

#include <cstdint>

namespace eod {

inline constexpr std::uint32_t kProtocolVersion = 1u;

// Fixed simulation tick rate (decoupled from client rendering FPS).
inline constexpr std::uint32_t kPhysicsTickRate = 60u;
inline constexpr float kFixedDelta = 1.0f / static_cast<float>(kPhysicsTickRate);
inline constexpr double kFixedDeltaDouble = 1.0 / static_cast<double>(kPhysicsTickRate);

// World physics constants (must match Godot Jolt Physics project settings).
inline constexpr float kGravity = 9.8f;
inline constexpr float kMaxPitchRad = 1.55334303f; // ~89 degrees
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;

// Black Ops Cold War style Multiplayer defaults (applied by MP game modes;
// PlayerStateSnapshot default hp remains 100.0f for core backward compatibility).
inline constexpr float kBocwMaxHp = 150.0f;
inline constexpr float kBocwHealthRegenDelaySec = 5.0f;
inline constexpr float kBocwHealthRegenPerSec = 35.0f;

// Validation / reconciliation tolerances.
inline constexpr float kReconciliationPosTolerance = 0.05f;
inline constexpr float kMaxAllowedSpeedTolerance = 1.05f;
inline constexpr float kMaxMuzzleEyeOffsetM = 0.75f;
inline constexpr float kMinDeltaTolerance = 0.001f;
inline constexpr float kMaxDeltaTolerance = 0.05f;

// Collision layers (1-based indices matching Godot project.godot layer_names/3d_physics/layer_*).
enum class CollisionLayer : std::uint32_t {
    World = 1,
    PlayerBody = 2,
    Hitboxes = 3,
    Viewmodel = 4,
    Projectiles = 5,
    Triggers = 6,
};

constexpr std::uint32_t layer_to_mask(CollisionLayer layer) noexcept {
    return 1u << (static_cast<std::uint32_t>(layer) - 1u);
}

// Collision bitmasks (0-based bit flags matching Godot PhysicsBody3D.collision_mask).
namespace CollisionMask {
inline constexpr std::uint32_t kWorld = layer_to_mask(CollisionLayer::World);
inline constexpr std::uint32_t kPlayerBody = layer_to_mask(CollisionLayer::PlayerBody);
inline constexpr std::uint32_t kHitboxes = layer_to_mask(CollisionLayer::Hitboxes);
inline constexpr std::uint32_t kViewmodel = layer_to_mask(CollisionLayer::Viewmodel);
inline constexpr std::uint32_t kProjectiles = layer_to_mask(CollisionLayer::Projectiles);
inline constexpr std::uint32_t kTriggers = layer_to_mask(CollisionLayer::Triggers);

inline constexpr std::uint32_t kPlayerMovement = kWorld | kPlayerBody;
inline constexpr std::uint32_t kBallisticTrace = kWorld | kHitboxes;
inline constexpr std::uint32_t kTriggerQuery = kPlayerBody | kProjectiles;
} // namespace CollisionMask

} // namespace eod
