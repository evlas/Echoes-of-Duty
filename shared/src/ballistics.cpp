#include "eod/ballistics.hpp"

#include <cctype>

namespace eod {

namespace {

bool equals_ascii_icase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0u; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace

SurfaceMaterial parse_surface_material(std::string_view name) noexcept {
    if (equals_ascii_icase(name, "wood") || equals_ascii_icase(name, "legno")) {
        return SurfaceMaterial::Wood;
    }
    if (equals_ascii_icase(name, "sheet_metal") || equals_ascii_icase(name, "metal") ||
        equals_ascii_icase(name, "lamiera")) {
        return SurfaceMaterial::SheetMetal;
    }
    if (equals_ascii_icase(name, "concrete") || equals_ascii_icase(name, "cemento")) {
        return SurfaceMaterial::Concrete;
    }
    if (equals_ascii_icase(name, "flesh")) {
        return SurfaceMaterial::Flesh;
    }
    return SurfaceMaterial::Default;
}

const char* surface_material_to_string(SurfaceMaterial mat) noexcept {
    switch (mat) {
    case SurfaceMaterial::Wood:
        return "wood";
    case SurfaceMaterial::SheetMetal:
        return "sheet_metal";
    case SurfaceMaterial::Concrete:
        return "concrete";
    case SurfaceMaterial::Flesh:
        return "flesh";
    case SurfaceMaterial::Default:
    default:
        return "default";
    }
}

MaterialPenetrationProfile get_material_penetration_profile(SurfaceMaterial mat) noexcept {
    switch (mat) {
    case SurfaceMaterial::Wood:
        return {1.4f, 0.90f, 0.78f, 0.55f};
    case SurfaceMaterial::SheetMetal:
        return {3.6f, 2.10f, 0.62f, 0.18f};
    case SurfaceMaterial::Concrete:
        return {5.5f, 3.20f, 0.45f, 0.28f};
    case SurfaceMaterial::Flesh:
        return {1.0f, 0.55f, 0.85f, 0.45f};
    case SurfaceMaterial::Default:
    default:
        return {4.0f, 2.50f, 0.55f, 0.20f};
    }
}

PenetrationOutcome evaluate_material_penetration(
    SurfaceMaterial material,
    float thickness_m,
    float current_penetration_power,
    float current_damage_ratio
) noexcept {
    PenetrationOutcome out{};
    if (current_penetration_power <= 0.0f || current_damage_ratio <= 0.0f) {
        return out;
    }

    const float safe_thickness = thickness_m > 0.01f ? thickness_m : 0.01f;
    const MaterialPenetrationProfile prof = get_material_penetration_profile(material);

    if (safe_thickness > prof.max_penetrable_thickness_m) {
        return out;
    }

    const float cost = safe_thickness * prof.cost_per_meter;
    if (cost >= current_penetration_power) {
        return out;
    }

    const float dmg_loss = clamp_f(safe_thickness * prof.damage_loss_per_meter, 0.0f, 0.95f);
    const float next_dmg_ratio = current_damage_ratio * (1.0f - dmg_loss);
    if (next_dmg_ratio <= 0.05f) {
        return out;
    }

    out.penetrated = true;
    out.remaining_penetration_power = current_penetration_power - cost;
    out.remaining_damage_ratio = next_dmg_ratio;
    out.velocity_multiplier = prof.velocity_retention;
    return out;
}

DamageCalculationResult compute_hybrid_hit_damage(
    const WeaponDataConfig& weapon,
    HitboxZone zone,
    float total_distance_m,
    float wallbang_damage_ratio,
    float current_hp,
    float current_armor
) noexcept {
    const float dropoff = weapon.evaluate_damage_dropoff(total_distance_m);
    const float effective_base = weapon.base_damage * dropoff * clamp_f(wallbang_damage_ratio, 0.0f, 1.0f);
    const float zone_mult = weapon.get_hitbox_multiplier(zone);
    const bool armored = (zone == HitboxZone::Head || zone == HitboxZone::UpperTorso || zone == HitboxZone::LowerTorso);

    return compute_ballistic_damage(
        effective_base,
        1.0f,
        0.0f,
        0.0f,
        0.0f,
        zone_mult,
        weapon.headshot_multiplier,
        zone,
        armored,
        weapon.armor_penetration,
        current_hp,
        current_armor
    );
}

void HybridBallisticPool::clear() noexcept {
    for (auto& s : slots_) {
        s.active = false;
    }
}

std::size_t HybridBallisticPool::active_count() const noexcept {
    std::size_t count = 0u;
    for (const auto& s : slots_) {
        if (s.active) {
            ++count;
        }
    }
    return count;
}

bool HybridBallisticPool::allocate_slot(std::size_t& out_index) noexcept {
    for (std::size_t i = 0u; i < slots_.size(); ++i) {
        if (!slots_[i].active) {
            out_index = i;
            return true;
        }
    }
    return false;
}

} // namespace eod
