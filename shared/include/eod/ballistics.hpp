#pragma once

#include "eod/hitboxes.hpp"
#include "eod/math_types.hpp"
#include "eod/weapon_data.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace eod {

// Shared collider metadata key present in both server/maps/ and client/maps/.
inline constexpr const char* kSurfaceMaterialMetaKey = "surface_material";

enum class SurfaceMaterial : std::uint8_t {
    Default = 0,
    Wood = 1,
    SheetMetal = 2,
    Concrete = 3,
    Flesh = 4,
};

struct MaterialPenetrationProfile {
    float cost_per_meter{2.0f};
    float damage_loss_per_meter{1.0f};
    float velocity_retention{0.65f};
    float max_penetrable_thickness_m{0.35f};
};

struct PenetrationOutcome {
    bool penetrated{false};
    float remaining_penetration_power{0.0f};
    float remaining_damage_ratio{0.0f};
    float velocity_multiplier{1.0f};
};

// Allocation-free segment hit record returned by world/target queries.
struct HybridSegmentHit {
    bool hit{false};
    bool is_player_hitbox{false};
    std::uint32_t target_id{0u};
    HitboxZone hitbox_zone{HitboxZone::None};
    SurfaceMaterial surface_material{SurfaceMaterial::Default};
    Vec3 entry_point{};
    Vec3 entry_normal{0.0f, 1.0f, 0.0f};
    Vec3 exit_point{};
    float distance_along_segment_m{0.0f};
    float thickness_m{0.0f};
    float target_hp{100.0f};
    float target_armor{100.0f};
};

struct HybridHitReport {
    bool is_player_hit{false};
    bool is_wallbang{false};
    std::uint32_t shooter_id{0u};
    std::uint32_t target_id{0u};
    std::uint16_t weapon_id{0u};
    std::uint32_t shot_tick{0u};
    HitboxZone hitbox_zone{HitboxZone::None};
    SurfaceMaterial surface_material{SurfaceMaterial::Default};
    Vec3 hit_point{};
    Vec3 hit_normal{0.0f, 1.0f, 0.0f};
    float total_distance_m{0.0f};
    float remaining_damage_ratio{1.0f};
    DamageCalculationResult damage{};
};

struct HybridProjectileSlot {
    bool active{false};
    std::uint32_t shooter_id{0u};
    std::uint32_t spawn_tick{0u};
    WeaponDataConfig weapon{};
    Vec3 position{};
    Vec3 velocity{};
    float distance_traveled_m{0.0f};
    float age_seconds{0.0f};
    float remaining_penetration_power{0.0f};
    float remaining_damage_ratio{1.0f};
    std::uint8_t penetrations_used{0u};
};

struct HybridFireSummary {
    bool hitscan_hit_player{false};
    bool handed_off_to_projectile{false};
    std::size_t spawned_slot_index{0u};
    std::uint8_t penetrations_performed{0u};
    std::size_t hit_count{0u};
    std::array<HybridHitReport, 4> hits{};
};

SurfaceMaterial parse_surface_material(std::string_view name) noexcept;
const char* surface_material_to_string(SurfaceMaterial mat) noexcept;
MaterialPenetrationProfile get_material_penetration_profile(SurfaceMaterial mat) noexcept;

PenetrationOutcome evaluate_material_penetration(
    SurfaceMaterial material,
    float thickness_m,
    float current_penetration_power,
    float current_damage_ratio
) noexcept;

DamageCalculationResult compute_hybrid_hit_damage(
    const WeaponDataConfig& weapon,
    HitboxZone zone,
    float total_distance_m,
    float wallbang_damage_ratio,
    float current_hp,
    float current_armor
) noexcept;

// Fixed-capacity, heap-allocation-free pool for hybrid hitscan + ballistic projectile simulation.
class HybridBallisticPool {
public:
    static constexpr std::size_t kMaxProjectiles = 128u;

    HybridBallisticPool() noexcept = default;

    void clear() noexcept;
    std::size_t active_count() const noexcept;
    const HybridProjectileSlot& slot(std::size_t index) const noexcept { return slots_[index]; }

    // Fires a shot: instant hitscan + wallbang under weapon.hitscan_threshold_m;
    // hands off residual energy to a pooled physical projectile with bullet drop beyond threshold.
    template <typename SegmentQueryFn>
    HybridFireSummary fire_hybrid_shot(
        std::uint32_t shooter_id,
        std::uint32_t shot_tick,
        const WeaponDataConfig& weapon,
        const Vec3& muzzle_origin,
        const Vec3& normalized_direction,
        SegmentQueryFn&& query_segment
    ) noexcept {
        HybridFireSummary summary{};
        const Vec3 dir = normalized_direction.normalized_or_zero();
        if (dir.length_sq() <= 0.5f) {
            return summary;
        }

        const float threshold = weapon.hitscan_threshold_m > 0.0f
                                    ? clamp_f(weapon.hitscan_threshold_m, 0.0f, weapon.max_range_m)
                                    : 0.0f;

        Vec3 cursor = muzzle_origin;
        float traveled = 0.0f;
        float pen_power = weapon.penetration_power;
        float dmg_ratio = 1.0f;
        std::uint8_t pen_used = 0u;

        while (traveled < threshold) {
            const float remaining = threshold - traveled;
            const Vec3 seg_end = cursor + dir * remaining;
            const HybridSegmentHit seg_hit = query_segment(cursor, seg_end, shooter_id);

            if (!seg_hit.hit) {
                cursor = seg_end;
                traveled = threshold;
                break;
            }

            const float hit_dist = traveled + seg_hit.distance_along_segment_m;
            if (seg_hit.is_player_hitbox) {
                if (summary.hit_count < summary.hits.size()) {
                    HybridHitReport report{};
                    report.is_player_hit = true;
                    report.is_wallbang = (pen_used > 0u);
                    report.shooter_id = shooter_id;
                    report.target_id = seg_hit.target_id;
                    report.weapon_id = weapon.weapon_id;
                    report.shot_tick = shot_tick;
                    report.hitbox_zone = seg_hit.hitbox_zone;
                    report.surface_material = SurfaceMaterial::Flesh;
                    report.hit_point = seg_hit.entry_point;
                    report.hit_normal = seg_hit.entry_normal;
                    report.total_distance_m = hit_dist;
                    report.remaining_damage_ratio = dmg_ratio;
                    report.damage = compute_hybrid_hit_damage(
                        weapon, seg_hit.hitbox_zone, hit_dist, dmg_ratio, seg_hit.target_hp, seg_hit.target_armor
                    );
                    summary.hits[summary.hit_count++] = report;
                }
                summary.hitscan_hit_player = true;
                summary.penetrations_performed = pen_used;
                return summary;
            }

            // World geometry hit: record surface impact and evaluate wallbang penetration.
            if (summary.hit_count < summary.hits.size()) {
                HybridHitReport wall_report{};
                wall_report.is_player_hit = false;
                wall_report.is_wallbang = (pen_used > 0u);
                wall_report.shooter_id = shooter_id;
                wall_report.weapon_id = weapon.weapon_id;
                wall_report.shot_tick = shot_tick;
                wall_report.surface_material = seg_hit.surface_material;
                wall_report.hit_point = seg_hit.entry_point;
                wall_report.hit_normal = seg_hit.entry_normal;
                wall_report.total_distance_m = hit_dist;
                wall_report.remaining_damage_ratio = dmg_ratio;
                summary.hits[summary.hit_count++] = wall_report;
            }

            if (pen_used >= weapon.max_penetrations) {
                summary.penetrations_performed = pen_used;
                return summary;
            }

            const PenetrationOutcome pen =
                evaluate_material_penetration(seg_hit.surface_material, seg_hit.thickness_m, pen_power, dmg_ratio);
            if (!pen.penetrated) {
                summary.penetrations_performed = pen_used;
                return summary;
            }

            pen_power = pen.remaining_penetration_power;
            dmg_ratio = pen.remaining_damage_ratio;
            ++pen_used;

            constexpr float kExitBias = 0.02f;
            cursor = seg_hit.exit_point + dir * kExitBias;
            traveled = hit_dist + seg_hit.thickness_m + kExitBias;
        }

        summary.penetrations_performed = pen_used;

        // Beyond hitscan threshold: spawn pooled physical projectile with bullet drop.
        if (traveled < weapon.max_range_m && dmg_ratio > 0.05f) {
            const float speed_retention = (pen_used > 0u) ? clamp_f(0.5f + 0.5f * dmg_ratio, 0.35f, 1.0f) : 1.0f;
            std::size_t idx = 0u;
            if (allocate_slot(idx)) {
                HybridProjectileSlot& s = slots_[idx];
                s.active = true;
                s.shooter_id = shooter_id;
                s.spawn_tick = shot_tick;
                s.weapon = weapon;
                s.position = cursor;
                s.velocity = dir * (weapon.muzzle_velocity * speed_retention);
                s.distance_traveled_m = traveled;
                s.age_seconds = 0.0f;
                s.remaining_penetration_power = pen_power;
                s.remaining_damage_ratio = dmg_ratio;
                s.penetrations_used = pen_used;
                summary.handed_off_to_projectile = true;
                summary.spawned_slot_index = idx;
            }
        }

        return summary;
    }

    // Advances all active pooled projectiles by dt with gravity (bullet drop), quadratic drag, and wallbang.
    template <typename SegmentQueryFn, typename HitCallbackFn>
    void step_active_projectiles(
        float dt,
        SegmentQueryFn&& query_segment,
        HitCallbackFn&& on_hit
    ) noexcept {
        if (dt <= 0.0f) {
            return;
        }

        for (auto& s : slots_) {
            if (!s.active) {
                continue;
            }

            const float speed = s.velocity.length();
            const Vec3 drag_accel = s.velocity * (-s.weapon.drag_coefficient * speed);
            const Vec3 grav_accel{0.0f, -s.weapon.bullet_gravity(), 0.0f};
            const Vec3 next_vel = s.velocity + (drag_accel + grav_accel) * dt;
            const Vec3 delta_pos = (s.velocity + next_vel) * (0.5f * dt);
            const Vec3 next_pos = s.position + delta_pos;
            const float step_len = delta_pos.length();

            const HybridSegmentHit seg_hit = query_segment(s.position, next_pos, s.shooter_id);
            if (seg_hit.hit) {
                const float total_dist = s.distance_traveled_m + seg_hit.distance_along_segment_m;
                if (seg_hit.is_player_hitbox) {
                    HybridHitReport report{};
                    report.is_player_hit = true;
                    report.is_wallbang = (s.penetrations_used > 0u);
                    report.shooter_id = s.shooter_id;
                    report.target_id = seg_hit.target_id;
                    report.weapon_id = s.weapon.weapon_id;
                    report.shot_tick = s.spawn_tick;
                    report.hitbox_zone = seg_hit.hitbox_zone;
                    report.surface_material = SurfaceMaterial::Flesh;
                    report.hit_point = seg_hit.entry_point;
                    report.hit_normal = seg_hit.entry_normal;
                    report.total_distance_m = total_dist;
                    report.remaining_damage_ratio = s.remaining_damage_ratio;
                    report.damage = compute_hybrid_hit_damage(
                        s.weapon,
                        seg_hit.hitbox_zone,
                        total_dist,
                        s.remaining_damage_ratio,
                        seg_hit.target_hp,
                        seg_hit.target_armor
                    );
                    on_hit(report);
                    s.active = false;
                    continue;
                }

                HybridHitReport wall_report{};
                wall_report.is_player_hit = false;
                wall_report.is_wallbang = (s.penetrations_used > 0u);
                wall_report.shooter_id = s.shooter_id;
                wall_report.weapon_id = s.weapon.weapon_id;
                wall_report.shot_tick = s.spawn_tick;
                wall_report.surface_material = seg_hit.surface_material;
                wall_report.hit_point = seg_hit.entry_point;
                wall_report.hit_normal = seg_hit.entry_normal;
                wall_report.total_distance_m = total_dist;
                wall_report.remaining_damage_ratio = s.remaining_damage_ratio;
                on_hit(wall_report);

                if (s.penetrations_used >= s.weapon.max_penetrations) {
                    s.active = false;
                    continue;
                }

                const PenetrationOutcome pen = evaluate_material_penetration(
                    seg_hit.surface_material,
                    seg_hit.thickness_m,
                    s.remaining_penetration_power,
                    s.remaining_damage_ratio
                );
                if (!pen.penetrated) {
                    s.active = false;
                    continue;
                }

                const Vec3 travel_dir = delta_pos.normalized_or_zero();
                s.remaining_penetration_power = pen.remaining_penetration_power;
                s.remaining_damage_ratio = pen.remaining_damage_ratio;
                s.velocity = next_vel * pen.velocity_multiplier;
                s.position = seg_hit.exit_point + travel_dir * 0.02f;
                s.distance_traveled_m = total_dist + seg_hit.thickness_m + 0.02f;
                s.age_seconds += dt;
                ++s.penetrations_used;
                continue;
            }

            s.position = next_pos;
            s.velocity = next_vel;
            s.distance_traveled_m += step_len;
            s.age_seconds += dt;

            if (s.distance_traveled_m >= s.weapon.max_range_m || s.age_seconds >= 3.0f) {
                s.active = false;
            }
        }
    }

private:
    bool allocate_slot(std::size_t& out_index) noexcept;

    std::array<HybridProjectileSlot, kMaxProjectiles> slots_{};
};

} // namespace eod
