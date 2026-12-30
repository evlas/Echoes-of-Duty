#pragma once

#include "eod/weapon_data.hpp"

#include <cstdint>

namespace eod {

enum class OpticAttachment : std::uint8_t {
    IronSights = 0,
    MicroflexLed = 1,
    AxialArms2x = 2,
};

enum class MuzzleAttachment : std::uint8_t {
    None = 0,
    Suppressor = 1,
    MuzzleBrake = 2,
    Compensator = 3,
};

enum class BarrelAttachment : std::uint8_t {
    Standard = 0,
    TaskForce = 1,
    ExtendedRange = 2,
};

enum class UnderbarrelAttachment : std::uint8_t {
    None = 0,
    FieldAgentGrip = 1,
    BruiserGrip = 2,
};

enum class MagazineAttachment : std::uint8_t {
    Standard = 0,
    ExtendedMag = 1,
    FastMag = 2,
};

struct GunsmithLoadout {
    std::uint16_t weapon_id{1u};
    OpticAttachment optic{OpticAttachment::IronSights};
    MuzzleAttachment muzzle{MuzzleAttachment::None};
    BarrelAttachment barrel{BarrelAttachment::Standard};
    UnderbarrelAttachment underbarrel{UnderbarrelAttachment::None};
    MagazineAttachment magazine{MagazineAttachment::Standard};

    bool is_suppressed() const noexcept {
        return muzzle == MuzzleAttachment::Suppressor;
    }

    float ads_speed_multiplier() const noexcept;
    float reload_speed_multiplier() const noexcept;

    static constexpr GunsmithLoadout make_standard() noexcept {
        return GunsmithLoadout{};
    }

    static constexpr GunsmithLoadout make_stealth_preset() noexcept {
        GunsmithLoadout l{};
        l.weapon_id = 1u;
        l.optic = OpticAttachment::MicroflexLed;
        l.muzzle = MuzzleAttachment::Suppressor;
        l.barrel = BarrelAttachment::ExtendedRange;
        l.underbarrel = UnderbarrelAttachment::FieldAgentGrip;
        l.magazine = MagazineAttachment::FastMag;
        return l;
    }

    static constexpr GunsmithLoadout make_task_force_preset() noexcept {
        GunsmithLoadout l{};
        l.weapon_id = 1u;
        l.optic = OpticAttachment::AxialArms2x;
        l.muzzle = MuzzleAttachment::Compensator;
        l.barrel = BarrelAttachment::TaskForce;
        l.underbarrel = UnderbarrelAttachment::FieldAgentGrip;
        l.magazine = MagazineAttachment::ExtendedMag;
        return l;
    }
};

// Deterministically applies Gunsmith attachment modifiers onto a base WeaponDataConfig.
WeaponDataConfig apply_gunsmith_loadout(
    const WeaponDataConfig& base,
    const GunsmithLoadout& loadout
) noexcept;

} // namespace eod
