cmake_minimum_required(VERSION 3.24)

project(eod_client LANGUAGES CXX)

option(EOD_BUILD_GDEXTENSION "Build Godot GDExtension shared library for client" ON)
option(EOD_BUILD_TESTS "Build client prediction unit tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Reuse shared deterministic C++ core (and GDExtension bindings when enabled).
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../shared" "${CMAKE_BINARY_DIR}/shared_build")

add_library(eod_client_core STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src/client_prediction.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/procedural_viewmodel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/remote_interpolator.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/positional_audio_math.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/frame_pacing_profiler.cpp"
)
target_include_directories(eod_client_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(eod_client_core
    PUBLIC
        eod::shared_core
)
set_target_properties(eod_client_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(eod_client_core PRIVATE /W4 /permissive- /fp:strict)
else()
    target_compile_options(eod_client_core PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math -ffp-contract=off)
endif()

if(EOD_BUILD_GDEXTENSION)
    add_library(eod_client SHARED
        "${CMAKE_CURRENT_SOURCE_DIR}/src/register_types.cpp"
    )
    target_link_libraries(eod_client
        PRIVATE
            eod_client_core
            eod::shared_gdext
    )

    if(WIN32)
        set(_EOD_LIB_DEBUG "eod_client.windows.debug.x86_64")
        set(_EOD_LIB_RELEASE "eod_client.windows.release.x86_64")
    elseif(APPLE)
        set(_EOD_LIB_DEBUG "eod_client.macos.debug")
        set(_EOD_LIB_RELEASE "eod_client.macos.release")
    else()
        set(_EOD_LIB_DEBUG "eod_client.linux.debug.x86_64")
        set(_EOD_LIB_RELEASE "eod_client.linux.release.x86_64")
    endif()

    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
        set(_EOD_LIB_NAME "${_EOD_LIB_RELEASE}")
    else()
        set(_EOD_LIB_NAME "${_EOD_LIB_DEBUG}")
    endif()

    set_target_properties(eod_client PROPERTIES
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
    add_executable(eod_client_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_client_prediction.cpp"
    )
    target_link_libraries(eod_client_tests PRIVATE eod_client_core)
    if(MSVC)
        target_compile_options(eod_client_tests PRIVATE /W4 /fp:strict)
    else()
        target_compile_options(eod_client_tests PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math -ffp-contract=off)
    endif()
    add_test(NAME eod_client_tests COMMAND eod_client_tests)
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
