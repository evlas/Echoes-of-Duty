cmake_minimum_required(VERSION 3.24)

project(eod_server LANGUAGES CXX)

option(EOD_BUILD_GDEXTENSION "Build Godot GDExtension shared library for dedicated server" ON)
option(EOD_BUILD_TESTS "Build server authority unit tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Reuse shared deterministic C++ core (and GDExtension bindings when enabled).
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../shared" "${CMAKE_BINARY_DIR}/shared_build")

add_library(eod_server_core STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src/server_authority.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/lag_compensation.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/room_manager.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/bot_ai.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/wave_director.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/mp_game_mode.cpp"
)
target_include_directories(eod_server_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(eod_server_core
    PUBLIC
        eod::shared_core
)
set_target_properties(eod_server_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(eod_server_core PRIVATE /W4 /permissive- /fp:strict)
else()
    target_compile_options(eod_server_core PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math -ffp-contract=off)
endif()

if(EOD_BUILD_GDEXTENSION)
    add_library(eod_server SHARED
        "${CMAKE_CURRENT_SOURCE_DIR}/src/register_types.cpp"
    )
    target_link_libraries(eod_server
        PRIVATE
            eod_server_core
            eod::shared_gdext
    )

    if(WIN32)
        set(_EOD_LIB_DEBUG "eod_server.windows.debug.x86_64")
        set(_EOD_LIB_RELEASE "eod_server.windows.release.x86_64")
    elseif(APPLE)
        set(_EOD_LIB_DEBUG "eod_server.macos.debug")
        set(_EOD_LIB_RELEASE "eod_server.macos.release")
    else()
        set(_EOD_LIB_DEBUG "eod_server.linux.debug.x86_64")
        set(_EOD_LIB_RELEASE "eod_server.linux.release.x86_64")
    endif()

    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
        set(_EOD_LIB_NAME "${_EOD_LIB_RELEASE}")
    else()
        set(_EOD_LIB_NAME "${_EOD_LIB_DEBUG}")
    endif()

    set_target_properties(eod_server PROPERTIES
        OUTPUT_NAME "${_EOD_LIB_NAME}"
        OUTPUT_NAME_DEBUG "${_EOD_LIB_DEBUG}"
        OUTPUT_NAME_RELEASE "${_EOD_LIB_RELEASE}"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin"
        LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/bin"
        LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/bin"
    )
endif()

if(EOD_BUILD_TESTS)
    enable_testing()
    add_executable(eod_server_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_server_authority.cpp"
    )
    target_link_libraries(eod_server_tests PRIVATE eod_server_core)
    if(MSVC)
        target_compile_options(eod_server_tests PRIVATE /W4 /fp:strict)
    else()
        target_compile_options(eod_server_tests PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math -ffp-contract=off)
    endif()
    add_test(NAME eod_server_tests COMMAND eod_server_tests)
endif()

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    set(_EOD_SYNC_MAPS_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/../tools/sync_maps.py")
    add_custom_target(sync_maps
        COMMAND "${Python3_EXECUTABLE}" "${_EOD_SYNC_MAPS_SCRIPT}"
        COMMENT "Synchronizing server/maps and client/maps from maps_src/"
        VERBATIM
    )
    add_custom_target(verify_maps
        COMMAND "${Python3_EXECUTABLE}" "${_EOD_SYNC_MAPS_SCRIPT}" --verify
        COMMENT "Verifying collision checksums and headless purity of exported maps"
        VERBATIM
    )
endif()
