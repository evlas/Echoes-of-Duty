#include "eod_gdext/shared_register_types.hpp"

#include "eod_gdext/deterministic_validator_gdext.hpp"
#include "eod_gdext/eod_constants_node.hpp"
#include "eod_gdext/movement_profile_resource.hpp"
#include "eod_gdext/weapon_data_resource.hpp"

#include <godot_cpp/core/class_db.hpp>

namespace eod {

void register_shared_types() {
    godot::ClassDB::register_class<EodSimulationConstants>();
    godot::ClassDB::register_class<WeaponData>();
    godot::ClassDB::register_class<MovementProfile>();
    godot::ClassDB::register_class<EodDeterministicValidator>();
}

void unregister_shared_types() {
    // Classes registered via ClassDB are automatically cleaned up by godot-cpp on uninitialize.
}

} // namespace eod
