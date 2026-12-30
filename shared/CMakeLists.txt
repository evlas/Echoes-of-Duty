cmake_minimum_required(VERSION 3.24)

project(eod_shared LANGUAGES CXX)

option(EOD_BUILD_GDEXTENSION "Build Godot GDExtension bindings for shared module" OFF)
option(EOD_BUILD_TESTS "Build shared core unit tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Pure deterministic C++20 core (zero OS-specific dependencies, linkable by both server/ and client/).
# Built as a position-independent STATIC library; object library alias eod::shared_core_obj is also available.
add_library(eod_shared_core STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src/net_packets.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/hitboxes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ballistics.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/deterministic_sim.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/character_controller.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/gunsmith.cpp"
)
add_library(eod::shared_core ALIAS eod_shared_core)

add_library(eod_shared_core_obj OBJECT
    "${CMAKE_CURRENT_SOURCE_DIR}/src/net_packets.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/hitboxes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ballistics.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/deterministic_sim.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/character_controller.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/gunsmith.cpp"
)
add_library(eod::shared_core_obj ALIAS eod_shared_core_obj)

target_include_directories(eod_shared_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_include_directories(eod_shared_core_obj
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

set_target_properties(eod_shared_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
set_target_properties(eod_shared_core_obj PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)

# Enforce deterministic floating-point semantics across GCC, Clang, and MSVC.
if(MSVC)
    target_compile_options(eod_shared_core PRIVATE /W4 /permissive- /fp:strict)
    target_compile_options(eod_shared_core_obj PRIVATE /W4 /permissive- /fp:strict)
else()
    target_compile_options(eod_shared_core PRIVATE
        -Wall -Wextra -Wpedantic
        -fno-fast-math -ffp-contract=off
    )
    target_compile_options(eod_shared_core_obj PRIVATE
        -Wall -Wextra -Wpedantic
        -fno-fast-math -ffp-contract=off
    )
endif()

# Optional GDExtension bindings (exposes constants, WeaponData, MovementProfile, EodDeterministicValidator).
if(EOD_BUILD_GDEXTENSION)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindOrFetchGodotCpp.cmake")

    add_library(eod_shared_gdext STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/gdext/src/eod_constants_node.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gdext/src/weapon_data_resource.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gdext/src/movement_profile_resource.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gdext/src/deterministic_validator_gdext.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gdext/src/shared_register_types.cpp"
    )
    add_library(eod::shared_gdext ALIAS eod_shared_gdext)

    target_include_directories(eod_shared_gdext
        PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/gdext/include"
    )

    target_link_libraries(eod_shared_gdext
        PUBLIC
            eod::shared_core
            godot::cpp
    )

    set_target_properties(eod_shared_gdext PROPERTIES
        POSITION_INDEPENDENT_CODE ON
    )

    if(MSVC)
        target_compile_options(eod_shared_gdext PRIVATE /W4 /permissive- /fp:strict)
    else()
        target_compile_options(eod_shared_gdext PRIVATE -Wall -Wextra -fno-fast-math -ffp-contract=off)
    endif()
endif()

if(EOD_BUILD_TESTS AND CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
    enable_testing()
    add_executable(eod_shared_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_shared_core.cpp"
    )
    target_link_libraries(eod_shared_tests PRIVATE eod::shared_core)
    if(MSVC)
        target_compile_options(eod_shared_tests PRIVATE /W4 /fp:strict)
    else()
        target_compile_options(eod_shared_tests PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math -ffp-contract=off)
    endif()
    add_test(NAME eod_shared_tests COMMAND eod_shared_tests)
endif()
