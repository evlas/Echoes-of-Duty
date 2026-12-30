#include "eod/gunsmith.hpp"

#include <cmath>

namespace eod {

float GunsmithLoadout::ads_speed_multiplier() const noexcept {
    float mult = 1.0f;
    switch (optic) {
        case OpticAttachment::IronSights:
            break;
        case OpticAttachment::MicroflexLed:
            mult *= 0.98f;
            break;
        case OpticAttachment::AxialArms2x:
            mult *= 0.88f;
            break;
    }
    if (muzzle == MuzzleAttachment::Suppressor) {
        mult *= 0.96f;
    }
    if (barrel == BarrelAttachment::TaskForce) {
        mult *= 0.94f;
    }
    if (magazine == MagazineAttachment::ExtendedMag) {
        mult *= 0.93f;
    }
    return clamp_f(mult, 0.55f, 1.35f);
}

float GunsmithLoadout::reload_speed_multiplier() const noexcept {
    switch (magazine) {
        case MagazineAttachment::FastMag:
            return 1.30f;
        case MagazineAttachment::ExtendedMag:
            return 0.86f;
        case MagazineAttachment::Standard:
        default:
            return 1.0f;
    }
}

WeaponDataConfig apply_gunsmith_loadout(
    const WeaponDataConfig& base,
    const GunsmithLoadout& loadout
) noexcept {
    WeaponDataConfig out = base;
    out.weapon_id = loadout.weapon_id;

    // 1. Optic: subtle ADS precision improvement
    switch (loadout.optic) {
        case OpticAttachment::IronSights:
            break;
        case OpticAttachment::MicroflexLed:
            out.ads_spread_rad *= 0.90f;
            break;
        case OpticAttachment::AxialArms2x:
            out.ads_spread_rad *= 0.78f;
            break;
    }

    // 2. Muzzle: suppressor hides radar pings at slight range/velocity cost;
    //    brake/compensator reduce horizontal/vertical recoil.
    switch (loadout.muzzle) {
        case MuzzleAttachment::None:
            break;
        case MuzzleAttachment::Suppressor:
            out.muzzle_velocity *= 0.92f;
            out.damage_falloff_start_m *= 0.88f;
            out.damage_falloff_end_m *= 0.88f;
            break;
        case MuzzleAttachment::MuzzleBrake:
            out.recoil_yaw_rad *= 0.78f;
            break;
        case MuzzleAttachment::Compensator:
            out.recoil_pitch_rad *= 0.82f;
            out.recoil_yaw_rad *= 1.06f;
            break;
    }

    // 3. Barrel: Task Force boosts damage/velocity/range with recoil trade-off.
    switch (loadout.barrel) {
        case BarrelAttachment::Standard:
            break;
        case BarrelAttachment::TaskForce:
            out.base_damage *= 1.12f;
            out.muzzle_velocity *= 1.20f;
            out.damage_falloff_start_m *= 1.25f;
            out.damage_falloff_end_m *= 1.25f;
            out.recoil_pitch_rad *= 1.15f;
            out.recoil_yaw_rad *= 1.12f;
            break;
        case BarrelAttachment::ExtendedRange:
            out.muzzle_velocity *= 1.14f;
            out.damage_falloff_start_m *= 1.35f;
            out.damage_falloff_end_m *= 1.35f;
            break;
    }

    // 4. Underbarrel: Field Agent Grip stabilizes recoil; Bruiser tightens hip/move spread.
    switch (loadout.underbarrel) {
        case UnderbarrelAttachment::None:
            break;
        case UnderbarrelAttachment::FieldAgentGrip:
            out.recoil_pitch_rad *= 0.85f;
            out.recoil_yaw_rad *= 0.80f;
            break;
        case UnderbarrelAttachment::BruiserGrip:
            out.move_spread_penalty_rad *= 0.78f;
            out.base_spread_rad *= 0.90f;
            break;
    }

    // 5. Magazine: ExtendedMag boosts capacity (+50%), FastMag keeps standard capacity.
    switch (loadout.magazine) {
        case MagazineAttachment::Standard:
        case MagazineAttachment::FastMag:
            break;
        case MagazineAttachment::ExtendedMag: {
            const float expanded = std::round(static_cast<float>(out.magazine_size) * 1.5f);
            out.magazine_size = static_cast<std::uint32_t>(clamp_f(expanded, 1.0f, 120.0f));
            break;
        }
    }

    // Clamp outputs to deterministic safe bounds.
    out.base_damage = clamp_f(out.base_damage, 1.0f, 300.0f);
    out.muzzle_velocity = clamp_f(out.muzzle_velocity, 120.0f, 1600.0f);
    out.damage_falloff_start_m = clamp_f(out.damage_falloff_start_m, 2.0f, 250.0f);
    out.damage_falloff_end_m = clamp_f(out.damage_falloff_end_m, out.damage_falloff_start_m + 1.0f, 400.0f);
    out.recoil_pitch_rad = clamp_f(out.recoil_pitch_rad, 0.001f, 0.12f);
    out.recoil_yaw_rad = clamp_f(out.recoil_yaw_rad, 0.0005f, 0.08f);
    out.ads_spread_rad = clamp_f(out.ads_spread_rad, 0.0002f, 0.08f);
    out.move_spread_penalty_rad = clamp_f(out.move_spread_penalty_rad, 0.0f, 0.15f);
    return out;
}

} // namespace eod
