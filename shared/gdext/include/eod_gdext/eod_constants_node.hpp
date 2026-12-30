#pragma once

#include "eod/ballistics.hpp"
#include "eod/hitboxes.hpp"
#include "eod/net_packets.hpp"
#include "eod/simulation_constants.hpp"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string.hpp>

namespace eod {

class EodSimulationConstants : public godot::RefCounted {
    GDCLASS(EodSimulationConstants, godot::RefCounted)

protected:
    static void _bind_methods();

public:
    enum CollisionLayerEnum {
        LAYER_WORLD = static_cast<int>(CollisionLayer::World),
        LAYER_PLAYER_BODY = static_cast<int>(CollisionLayer::PlayerBody),
        LAYER_HITBOXES = static_cast<int>(CollisionLayer::Hitboxes),
        LAYER_VIEWMODEL = static_cast<int>(CollisionLayer::Viewmodel),
        LAYER_PROJECTILES = static_cast<int>(CollisionLayer::Projectiles),
        LAYER_TRIGGERS = static_cast<int>(CollisionLayer::Triggers),
    };

    enum CollisionMaskEnum {
        MASK_WORLD = static_cast<int>(CollisionMask::kWorld),
        MASK_PLAYER_BODY = static_cast<int>(CollisionMask::kPlayerBody),
        MASK_HITBOXES = static_cast<int>(CollisionMask::kHitboxes),
        MASK_VIEWMODEL = static_cast<int>(CollisionMask::kViewmodel),
        MASK_PROJECTILES = static_cast<int>(CollisionMask::kProjectiles),
        MASK_TRIGGERS = static_cast<int>(CollisionMask::kTriggers),
    };

    enum InputButtonEnum {
        BTN_JUMP = static_cast<int>(InputButton::kJump),
        BTN_CROUCH = static_cast<int>(InputButton::kCrouch),
        BTN_SPRINT = static_cast<int>(InputButton::kSprint),
        BTN_WALK = static_cast<int>(InputButton::kWalk),
        BTN_FIRE = static_cast<int>(InputButton::kFire),
        BTN_ADS = static_cast<int>(InputButton::kAds),
        BTN_RELOAD = static_cast<int>(InputButton::kReload),
        BTN_INTERACT = static_cast<int>(InputButton::kInteract),
        BTN_LEAN_LEFT = static_cast<int>(InputButton::kLeanLeft),
        BTN_LEAN_RIGHT = static_cast<int>(InputButton::kLeanRight),
        BTN_TACTICAL_SPRINT = static_cast<int>(InputButton::kTacticalSprint),
    };

    enum MovementStateEnum {
        STATE_IDLE = static_cast<int>(MovementState::Idle),
        STATE_WALK = static_cast<int>(MovementState::Walk),
        STATE_TACTICAL_WALK = static_cast<int>(MovementState::TacticalWalk),
        STATE_SPRINT = static_cast<int>(MovementState::Sprint),
        STATE_TACTICAL_SPRINT = static_cast<int>(MovementState::TacticalSprint),
        STATE_CROUCH = static_cast<int>(MovementState::Crouch),
        STATE_SLIDE = static_cast<int>(MovementState::Slide),
        STATE_AIRBORNE = static_cast<int>(MovementState::Airborne),
        STATE_MANTLE = static_cast<int>(MovementState::Mantle),
        STATE_VAULT = static_cast<int>(MovementState::Vault),
    };

    enum PlayerStanceEnum {
        STANCE_STANDING = static_cast<int>(PlayerStance::Standing),
        STANCE_CROUCHING = static_cast<int>(PlayerStance::Crouching),
        STANCE_PRONE = static_cast<int>(PlayerStance::Prone),
    };

    enum HitboxZoneEnum {
        ZONE_NONE = static_cast<int>(HitboxZone::None),
        ZONE_HEAD = static_cast<int>(HitboxZone::Head),
        ZONE_NECK = static_cast<int>(HitboxZone::Neck),
        ZONE_UPPER_TORSO = static_cast<int>(HitboxZone::UpperTorso),
        ZONE_LOWER_TORSO = static_cast<int>(HitboxZone::LowerTorso),
        ZONE_LEFT_ARM = static_cast<int>(HitboxZone::LeftArm),
        ZONE_RIGHT_ARM = static_cast<int>(HitboxZone::RightArm),
        ZONE_LEFT_LEG = static_cast<int>(HitboxZone::LeftLeg),
        ZONE_RIGHT_LEG = static_cast<int>(HitboxZone::RightLeg),
    };

    enum SurfaceMaterialEnum {
        MAT_DEFAULT = static_cast<int>(SurfaceMaterial::Default),
        MAT_WOOD = static_cast<int>(SurfaceMaterial::Wood),
        MAT_SHEET_METAL = static_cast<int>(SurfaceMaterial::SheetMetal),
        MAT_CONCRETE = static_cast<int>(SurfaceMaterial::Concrete),
        MAT_FLESH = static_cast<int>(SurfaceMaterial::Flesh),
    };

    static int get_protocol_version();
    static godot::String get_surface_material_meta_key();
    static int get_physics_tick_rate();
    static float get_fixed_delta();
    static float get_gravity();
    static int get_collision_mask_player_movement();
    static int get_collision_mask_ballistic_trace();
    static int get_collision_mask_trigger_query();
};

} // namespace eod

VARIANT_ENUM_CAST(eod::EodSimulationConstants::CollisionLayerEnum);
VARIANT_ENUM_CAST(eod::EodSimulationConstants::CollisionMaskEnum);
VARIANT_ENUM_CAST(eod::EodSimulationConstants::InputButtonEnum);
VARIANT_ENUM_CAST(eod::EodSimulationConstants::MovementStateEnum);
VARIANT_ENUM_CAST(eod::EodSimulationConstants::PlayerStanceEnum);
VARIANT_ENUM_CAST(eod::EodSimulationConstants::HitboxZoneEnum);
VARIANT_ENUM_CAST(eod::EodSimulationConstants::SurfaceMaterialEnum);
