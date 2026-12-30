#include "eod/hitboxes.hpp"

#include <cmath>
#include <limits>

namespace eod {

namespace {

// Tests ray vs infinite cylinder capped by two hemispheres (exact capsule intersection).
bool intersect_ray_sphere(
    const Ray& ray,
    const Vec3& center,
    float radius,
    float max_distance,
    float& out_t
) noexcept {
    const Vec3 m = ray.origin - center;
    const float b = m.dot(ray.direction);
    const float c = m.dot(m) - radius * radius;
    if (c > 0.0f && b > 0.0f) {
        return false;
    }
    const float discr = b * b - c;
    if (discr < 0.0f) {
        return false;
    }
    float t = -b - std::sqrt(discr);
    if (t < 0.0f) {
        t = 0.0f;
    }
    if (t > max_distance) {
        return false;
    }
    out_t = t;
    return true;
}

} // namespace

std::array<HitboxCapsule, 8> get_stance_hitboxes(PlayerStance stance) noexcept {
    if (stance == PlayerStance::Crouching) {
        return {{
            {HitboxZone::Head, {0.0f, 1.02f, -0.06f}, {0.0f, 1.12f, -0.06f}, 0.125f, 2.5f, true},
            {HitboxZone::UpperTorso, {0.0f, 0.72f, -0.02f}, {0.0f, 0.94f, -0.04f}, 0.21f, 1.0f, true},
            {HitboxZone::LowerTorso, {0.0f, 0.48f, 0.02f}, {0.0f, 0.70f, 0.0f}, 0.19f, 1.15f, true},
            {HitboxZone::Neck, {0.0f, 0.94f, -0.04f}, {0.0f, 1.02f, -0.05f}, 0.075f, 1.8f, false},
            {HitboxZone::LeftArm, {-0.26f, 0.72f, -0.05f}, {-0.28f, 0.92f, -0.18f}, 0.085f, 0.85f, false},
            {HitboxZone::RightArm, {0.26f, 0.72f, -0.05f}, {0.28f, 0.92f, -0.18f}, 0.085f, 0.85f, false},
            {HitboxZone::LeftLeg, {-0.14f, 0.06f, 0.04f}, {-0.14f, 0.48f, 0.0f}, 0.105f, 0.75f, false},
            {HitboxZone::RightLeg, {0.14f, 0.06f, 0.04f}, {0.14f, 0.48f, 0.0f}, 0.105f, 0.75f, false},
        }};
    }

    if (stance == PlayerStance::Prone) {
        return {{
            {HitboxZone::Head, {0.0f, 0.24f, -0.72f}, {0.0f, 0.24f, -0.60f}, 0.125f, 2.5f, true},
            {HitboxZone::UpperTorso, {0.0f, 0.20f, -0.52f}, {0.0f, 0.20f, -0.22f}, 0.19f, 1.0f, true},
            {HitboxZone::LowerTorso, {0.0f, 0.18f, -0.22f}, {0.0f, 0.18f, 0.08f}, 0.17f, 1.15f, true},
            {HitboxZone::Neck, {0.0f, 0.22f, -0.60f}, {0.0f, 0.22f, -0.52f}, 0.075f, 1.8f, false},
            {HitboxZone::LeftArm, {-0.22f, 0.16f, -0.65f}, {-0.24f, 0.16f, -0.35f}, 0.08f, 0.85f, false},
            {HitboxZone::RightArm, {0.22f, 0.16f, -0.65f}, {0.24f, 0.16f, -0.35f}, 0.08f, 0.85f, false},
            {HitboxZone::LeftLeg, {-0.13f, 0.13f, 0.08f}, {-0.13f, 0.13f, 0.78f}, 0.095f, 0.75f, false},
            {HitboxZone::RightLeg, {0.13f, 0.13f, 0.08f}, {0.13f, 0.13f, 0.78f}, 0.095f, 0.75f, false},
        }};
    }

    // Standing (1.80m tall, feet at y=0, eyes at y=1.62).
    return {{
        {HitboxZone::Head, {0.0f, 1.56f, 0.0f}, {0.0f, 1.68f, 0.0f}, 0.125f, 2.5f, true},
        {HitboxZone::Neck, {0.0f, 1.46f, 0.0f}, {0.0f, 1.55f, 0.0f}, 0.075f, 1.8f, false},
        {HitboxZone::UpperTorso, {0.0f, 1.12f, 0.0f}, {0.0f, 1.44f, 0.0f}, 0.21f, 1.0f, true},
        {HitboxZone::LowerTorso, {0.0f, 0.86f, 0.0f}, {0.0f, 1.10f, 0.0f}, 0.19f, 1.15f, true},
        {HitboxZone::LeftArm, {-0.28f, 1.02f, 0.0f}, {-0.28f, 1.40f, 0.0f}, 0.085f, 0.85f, false},
        {HitboxZone::RightArm, {0.28f, 1.02f, 0.0f}, {0.28f, 1.40f, 0.0f}, 0.085f, 0.85f, false},
        {HitboxZone::LeftLeg, {-0.13f, 0.08f, 0.0f}, {-0.13f, 0.84f, 0.0f}, 0.105f, 0.75f, false},
        {HitboxZone::RightLeg, {0.13f, 0.08f, 0.0f}, {0.13f, 0.84f, 0.0f}, 0.105f, 0.75f, false},
    }};
}

bool intersect_ray_capsule(
    const Ray& ray,
    const Vec3& capsule_a,
    const Vec3& capsule_b,
    float radius,
    float max_distance,
    float& out_distance,
    Vec3& out_point
) noexcept {
    const Vec3 dir = ray.direction.normalized_or_zero();
    if (dir.length_sq() <= 0.5f || radius <= 0.0f || max_distance < 0.0f) {
        return false;
    }

    const Ray unit_ray{ray.origin, dir};
    const Vec3 ab = capsule_b - capsule_a;
    const float ab_dot_ab = ab.dot(ab);

    float best_t = std::numeric_limits<float>::infinity();
    bool hit = false;

    auto try_sphere = [&](const Vec3& center) {
        float t = 0.0f;
        if (intersect_ray_sphere(unit_ray, center, radius, max_distance, t) && t < best_t) {
            best_t = t;
            hit = true;
        }
    };

    try_sphere(capsule_a);
    if (ab_dot_ab > 1e-8f) {
        try_sphere(capsule_b);

        // Infinite cylinder test clamped to segment [capsule_a, capsule_b].
        const Vec3 oa = unit_ray.origin - capsule_a;
        const float ab_dot_d = ab.dot(unit_ray.direction);
        const float ab_dot_oa = ab.dot(oa);

        const float a = ab_dot_ab - ab_dot_d * ab_dot_d;
        const float b = ab_dot_ab * oa.dot(unit_ray.direction) - ab_dot_oa * ab_dot_d;
        const float c = ab_dot_ab * (oa.dot(oa) - radius * radius) - ab_dot_oa * ab_dot_oa;

        if (std::fabs(a) > 1e-8f) {
            const float discr = b * b - a * c;
            if (discr >= 0.0f) {
                const float sqrt_d = std::sqrt(discr);
                const float t = (-b - sqrt_d) / a;
                if (t >= 0.0f && t <= max_distance && t < best_t) {
                    const float proj = ab_dot_oa + t * ab_dot_d;
                    if (proj >= 0.0f && proj <= ab_dot_ab) {
                        best_t = t;
                        hit = true;
                    }
                }
            }
        }
    }

    if (!hit) {
        return false;
    }

    out_distance = best_t;
    out_point = unit_ray.origin + unit_ray.direction * best_t;
    return true;
}

HitboxRaycastResult raycast_player_hitboxes(
    const Ray& ray,
    float max_distance,
    const Vec3& player_feet_pos,
    float player_yaw_rad,
    PlayerStance stance
) noexcept {
    HitboxRaycastResult best{};
    best.distance = max_distance;

    const auto capsules = get_stance_hitboxes(stance);
    for (const auto& capsule : capsules) {
        const Vec3 world_a = player_feet_pos + rotate_y(capsule.local_a, player_yaw_rad);
        const Vec3 world_b = player_feet_pos + rotate_y(capsule.local_b, player_yaw_rad);

        float dist = 0.0f;
        Vec3 point{};
        if (intersect_ray_capsule(ray, world_a, world_b, capsule.radius, best.distance, dist, point)) {
            best.hit = true;
            best.zone = capsule.zone;
            best.distance = dist;
            best.hit_position = point;
            best.damage_multiplier = capsule.damage_multiplier;
            best.armored = capsule.armored;
        }
    }

    return best;
}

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
) noexcept {
    DamageCalculationResult result{};
    result.new_hp = current_hp;
    result.new_armor = current_armor;

    if (base_damage <= 0.0f || current_hp <= 0.0f) {
        return result;
    }

    float falloff = 1.0f;
    if (falloff_end_m > falloff_start_m && distance_m > falloff_start_m) {
        const float t = clamp_f((distance_m - falloff_start_m) / (falloff_end_m - falloff_start_m), 0.0f, 1.0f);
        falloff = lerp_f(1.0f, clamp_f(min_damage_ratio, 0.0f, 1.0f), t);
    }

    const float effective_mult =
        (zone == HitboxZone::Head && headshot_multiplier_override > 0.0f)
            ? headshot_multiplier_override
            : zone_multiplier;

    const float raw_damage = base_damage * falloff * effective_mult;

    float hp_dmg = raw_damage;
    float armor_dmg = 0.0f;

    if (zone_armored && current_armor > 0.0f) {
        const float pen = clamp_f(armor_penetration, 0.0f, 1.0f);
        const float absorbed_ratio = 1.0f - pen;
        const float desired_armor_dmg = raw_damage * absorbed_ratio * 0.5f;
        if (desired_armor_dmg <= current_armor) {
            armor_dmg = desired_armor_dmg;
            hp_dmg = raw_damage * (pen + absorbed_ratio * 0.2f);
        } else {
            const float covered_fraction = desired_armor_dmg > 1e-6f ? (current_armor / desired_armor_dmg) : 0.0f;
            armor_dmg = current_armor;
            const float shielded_dmg = raw_damage * covered_fraction * (pen + absorbed_ratio * 0.2f);
            const float unshielded_dmg = raw_damage * (1.0f - covered_fraction);
            hp_dmg = shielded_dmg + unshielded_dmg;
            result.armor_broken = true;
        }
    }

    result.hp_damage = hp_dmg;
    result.armor_damage = armor_dmg;
    result.new_hp = current_hp > hp_dmg ? (current_hp - hp_dmg) : 0.0f;
    result.new_armor = current_armor > armor_dmg ? (current_armor - armor_dmg) : 0.0f;
    result.killed = (result.new_hp <= 0.0f);
    return result;
}

const char* hitbox_zone_group_name(HitboxZone zone) noexcept {
    switch (zone) {
    case HitboxZone::Head:
    case HitboxZone::Neck:
        return "Head";
    case HitboxZone::UpperTorso:
        return "Torso";
    case HitboxZone::LowerTorso:
        return "Stomach";
    case HitboxZone::LeftArm:
    case HitboxZone::RightArm:
        return "Arms";
    case HitboxZone::LeftLeg:
    case HitboxZone::RightLeg:
        return "Legs";
    case HitboxZone::None:
    default:
        return "Torso";
    }
}

RagdollDeathImpulse compute_ragdoll_death_impulse(
    HitboxZone zone,
    const Vec3& hit_pos,
    const Vec3& hit_direction,
    float damage_applied,
    bool is_headshot
) noexcept {
    RagdollDeathImpulse out{};
    out.target_zone = (zone == HitboxZone::None) ? HitboxZone::UpperTorso : zone;
    out.world_point = hit_pos;

    Vec3 dir = hit_direction.normalized_or_zero();
    if (dir.length_sq() <= 0.5f) {
        dir = {0.0f, 0.15f, -1.0f};
        dir = dir.normalized_or_zero();
    }

    // Slight upward lift keeps dramatic ragdoll reactions grounded without flying away.
    Vec3 lifted = (dir + Vec3{0.0f, is_headshot ? 0.22f : 0.12f, 0.0f}).normalized_or_zero();
    const float dmg = damage_applied > 0.0f ? damage_applied : 25.0f;
    float mag = 4.5f + dmg * (is_headshot ? 0.16f : 0.10f);
    mag = clamp_f(mag, 4.5f, 22.0f);

    out.impulse_magnitude = mag;
    out.linear_impulse = lifted * mag;
    return out;
}

} // namespace eod
