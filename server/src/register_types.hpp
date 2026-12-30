#pragma once

#include <gdextension_interface.h>
#include <godot_cpp/core/defs.hpp>

extern "C" {
GDExtensionBool GDE_EXPORT eod_server_library_init(
    GDExtensionInterfaceGetProcAddress p_get_proc_address,
    const GDExtensionClassLibraryPtr p_library,
    GDExtensionInitialization* r_initialization
);
}
