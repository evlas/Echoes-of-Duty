#pragma once

#include "eod/math_types.hpp"
#include "eod/net_packets.hpp"

#include <array>
#include <cstdint>

namespace eod {

enum class HitboxZone : std::uint8_t {
    None = 0,
    Head = 1,
    Neck = 2,
    UpperTorso = 3,
    LowerTorso = 4,
    LeftArm = 5,
    RightArm = 6,
    LeftLeg = 7,
    RightLeg = 8,
};

struct HitboxCapsule {
    HitboxZone zone{HitboxZone::None};
    Vec3 local_a{};
    Vec3 local_b{};
    float radius{0.1f};
    float damage_multiplier{1.0f};
    bool armored{false};
};

struct HitboxRaycastResult {
    bool hit{false};
    HitboxZone zone{HitboxZone::None};
    float distance{0.0f};
    Vec3 hit_position{};
    float damage_multiplier{1.0f};
    bool armored{false};
};

struct DamageCalculationResult {
    float hp_damage{0.0f};
    float armor_damage{0.0f};
    float new_hp{0.0f};
    float new_armor{0.0f};
    bool armor_broken{false};
    bool killed{false};
};

struct RagdollDeathImpulse {
    HitboxZone target_zone{HitboxZone::UpperTorso};
    Vec3 world_point{};
    Vec3 linear_impulse{};
    float impulse_magnitude{0.0f};
};

// Maps a detailed anatomical HitboxZone to one of the 5 canonical groups:
// "Head", "Torso", "Stomach", "Arms", "Legs".
const char* hitbox_zone_group_name(HitboxZone zone) noexcept;

// Computes a clamped physically realistic linear impulse for Jolt ragdoll activation on death.
RagdollDeathImpulse compute_ragdoll_death_impulse(
    HitboxZone zone,
    const Vec3& hit_pos,
    const Vec3& hit_direction,
    float damage_applied,
    bool is_headshot
) noexcept;

// Returns deterministic anatomical capsule definitions in player-local space
// (origin at feet, +Y up, -Z forward).
std::array<HitboxCapsule, 8> get_stance_hitboxes(PlayerStance stance) noexcept;

// Exact ray-vs-capsule intersection (returns closest non-negative hit distance along ray.direction).
bool intersect_ray_capsule(
    const Ray& ray,
    const Vec3& capsule_a,
    const Vec3& capsule_b,
    float radius,
    float max_distance,
    float& out_distance,
    Vec3& out_point
) noexcept;

// Transforms stance hitboxes to world space (feet position + yaw) and finds nearest intersection.
HitboxRaycastResult raycast_player_hitboxes(
    const Ray& ray,
    float max_distance,
    const Vec3& player_feet_pos,
    float player_yaw_rad,
    PlayerStance stance
) noexcept;

// Computes deterministic damage with distance falloff, hitbox zone multiplier, and armor penetration.
DamageCalculationResult compute_ballistic_damage(
    float base_damage,
    float min_damage_ratio,
    float falloff_start_m,
    float falloff_end_m,
    float distance_m,
    float zone_multiplier,
    float headshot_multiplier_override,
    HitboxZone zone,
    bool zone_armored,
    float armor_penetration,
    float current_hp,
    float current_armor
) noexcept;

} // namespace eod
