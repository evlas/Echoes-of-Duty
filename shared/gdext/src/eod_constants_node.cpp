#include "eod_gdext/eod_constants_node.hpp"

#include "eod/simulation_constants.hpp"

namespace eod {

void EodSimulationConstants::_bind_methods() {
    godot::ClassDB::bind_static_method("EodSimulationConstants", godot::D_METHOD("get_protocol_version"), &EodSimulationConstants::get_protocol_version);
    godot::ClassDB::bind_static_method("EodSimulationConstants", godot::D_METHOD("get_surface_material_meta_key"), &EodSimulationConstants::get_surface_material_meta_key);
    godot::ClassDB::bind_static_method("EodSimulationConstants", godot::D_METHOD("get_physics_tick_rate"), &EodSimulationConstants::get_physics_tick_rate);
    godot::ClassDB::bind_static_method("EodSimulationConstants", godot::D_METHOD("get_fixed_delta"), &EodSimulationConstants::get_fixed_delta);
    godot::ClassDB::bind_static_method("EodSimulationConstants", godot::D_METHOD("get_gravity"), &EodSimulationConstants::get_gravity);
    godot::ClassDB::bind_static_method("EodSimulationConstants", godot::D_METHOD("get_collision_mask_player_movement"), &EodSimulationConstants::get_collision_mask_player_movement);
    godot::ClassDB::bind_static_method("EodSimulationConstants", godot::D_METHOD("get_collision_mask_ballistic_trace"), &EodSimulationConstants::get_collision_mask_ballistic_trace);
    godot::ClassDB::bind_static_method("EodSimulationConstants", godot::D_METHOD("get_collision_mask_trigger_query"), &EodSimulationConstants::get_collision_mask_trigger_query);

    BIND_ENUM_CONSTANT(LAYER_WORLD);
    BIND_ENUM_CONSTANT(LAYER_PLAYER_BODY);
    BIND_ENUM_CONSTANT(LAYER_HITBOXES);
    BIND_ENUM_CONSTANT(LAYER_VIEWMODEL);
    BIND_ENUM_CONSTANT(LAYER_PROJECTILES);
    BIND_ENUM_CONSTANT(LAYER_TRIGGERS);

    BIND_ENUM_CONSTANT(MASK_WORLD);
    BIND_ENUM_CONSTANT(MASK_PLAYER_BODY);
    BIND_ENUM_CONSTANT(MASK_HITBOXES);
    BIND_ENUM_CONSTANT(MASK_VIEWMODEL);
    BIND_ENUM_CONSTANT(MASK_PROJECTILES);
    BIND_ENUM_CONSTANT(MASK_TRIGGERS);

    BIND_ENUM_CONSTANT(BTN_JUMP);
    BIND_ENUM_CONSTANT(BTN_CROUCH);
    BIND_ENUM_CONSTANT(BTN_SPRINT);
    BIND_ENUM_CONSTANT(BTN_WALK);
    BIND_ENUM_CONSTANT(BTN_FIRE);
    BIND_ENUM_CONSTANT(BTN_ADS);
    BIND_ENUM_CONSTANT(BTN_RELOAD);
    BIND_ENUM_CONSTANT(BTN_INTERACT);
    BIND_ENUM_CONSTANT(BTN_LEAN_LEFT);
    BIND_ENUM_CONSTANT(BTN_LEAN_RIGHT);
    BIND_ENUM_CONSTANT(BTN_TACTICAL_SPRINT);

    BIND_ENUM_CONSTANT(STATE_IDLE);
    BIND_ENUM_CONSTANT(STATE_WALK);
    BIND_ENUM_CONSTANT(STATE_TACTICAL_WALK);
    BIND_ENUM_CONSTANT(STATE_SPRINT);
    BIND_ENUM_CONSTANT(STATE_TACTICAL_SPRINT);
    BIND_ENUM_CONSTANT(STATE_CROUCH);
    BIND_ENUM_CONSTANT(STATE_SLIDE);
    BIND_ENUM_CONSTANT(STATE_AIRBORNE);
    BIND_ENUM_CONSTANT(STATE_MANTLE);
    BIND_ENUM_CONSTANT(STATE_VAULT);

    BIND_ENUM_CONSTANT(STANCE_STANDING);
    BIND_ENUM_CONSTANT(STANCE_CROUCHING);
    BIND_ENUM_CONSTANT(STANCE_PRONE);

    BIND_ENUM_CONSTANT(ZONE_NONE);
    BIND_ENUM_CONSTANT(ZONE_HEAD);
    BIND_ENUM_CONSTANT(ZONE_NECK);
    BIND_ENUM_CONSTANT(ZONE_UPPER_TORSO);
    BIND_ENUM_CONSTANT(ZONE_LOWER_TORSO);
    BIND_ENUM_CONSTANT(ZONE_LEFT_ARM);
    BIND_ENUM_CONSTANT(ZONE_RIGHT_ARM);
    BIND_ENUM_CONSTANT(ZONE_LEFT_LEG);
    BIND_ENUM_CONSTANT(ZONE_RIGHT_LEG);

    BIND_ENUM_CONSTANT(MAT_DEFAULT);
    BIND_ENUM_CONSTANT(MAT_WOOD);
    BIND_ENUM_CONSTANT(MAT_SHEET_METAL);
    BIND_ENUM_CONSTANT(MAT_CONCRETE);
    BIND_ENUM_CONSTANT(MAT_FLESH);
}

int EodSimulationConstants::get_protocol_version() {
    return static_cast<int>(kProtocolVersion);
}

godot::String EodSimulationConstants::get_surface_material_meta_key() {
    return godot::String(kSurfaceMaterialMetaKey);
}

int EodSimulationConstants::get_physics_tick_rate() {
    return static_cast<int>(kPhysicsTickRate);
}

float EodSimulationConstants::get_fixed_delta() {
    return kFixedDelta;
}

float EodSimulationConstants::get_gravity() {
    return kGravity;
}

int EodSimulationConstants::get_collision_mask_player_movement() {
    return static_cast<int>(CollisionMask::kPlayerMovement);
}

int EodSimulationConstants::get_collision_mask_ballistic_trace() {
    return static_cast<int>(CollisionMask::kBallisticTrace);
}

int EodSimulationConstants::get_collision_mask_trigger_query() {
    return static_cast<int>(CollisionMask::kTriggerQuery);
}

} // namespace eod
