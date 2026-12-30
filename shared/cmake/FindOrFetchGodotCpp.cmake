# Shared CMake helper to locate or fetch godot-cpp without global pip or sudo.
include_guard(GLOBAL)

if(TARGET godot::cpp)
    return()
endif()

set(EOD_GODOT_CPP_DIR "" CACHE PATH "Path to an existing local godot-cpp checkout")
set(EOD_GODOT_CPP_GIT_TAG "4.8" CACHE STRING "Git tag/branch to fetch for godot-cpp when not provided locally")

if(NOT EOD_GODOT_CPP_DIR AND DEFINED ENV{GODOT_CPP_DIR} AND NOT "$ENV{GODOT_CPP_DIR}" STREQUAL "")
    set(EOD_GODOT_CPP_DIR "$ENV{GODOT_CPP_DIR}")
endif()

get_filename_component(_EOD_DEFAULT_GODOT_CPP_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../../third_party/godot-cpp"
    ABSOLUTE
)

if(NOT EOD_GODOT_CPP_DIR AND EXISTS "${_EOD_DEFAULT_GODOT_CPP_DIR}/CMakeLists.txt")
    set(EOD_GODOT_CPP_DIR "${_EOD_DEFAULT_GODOT_CPP_DIR}")
endif()

if(NOT DEFINED GODOTCPP_TARGET OR "${GODOTCPP_TARGET}" STREQUAL "")
    if(CMAKE_CONFIGURATION_TYPES)
        set(GODOTCPP_TARGET "template_debug" CACHE STRING "godot-cpp build target")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
        set(GODOTCPP_TARGET "template_release" CACHE STRING "godot-cpp build target")
    else()
        set(GODOTCPP_TARGET "template_debug" CACHE STRING "godot-cpp build target")
    endif()
endif()

if(EOD_GODOT_CPP_DIR AND EXISTS "${EOD_GODOT_CPP_DIR}/CMakeLists.txt")
    message(STATUS "[EOD] Using local godot-cpp from: ${EOD_GODOT_CPP_DIR}")
    add_subdirectory("${EOD_GODOT_CPP_DIR}" "${CMAKE_BINARY_DIR}/_deps/godot-cpp-build" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    message(STATUS "[EOD] Fetching godot-cpp (${EOD_GODOT_CPP_GIT_TAG}) via FetchContent")
    FetchContent_Declare(
        godot_cpp
        GIT_REPOSITORY https://github.com/godotengine/godot-cpp.git
        GIT_TAG        "${EOD_GODOT_CPP_GIT_TAG}"
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(godot_cpp)
endif()

if(NOT TARGET godot::cpp AND TARGET godot-cpp)
    add_library(godot::cpp ALIAS godot-cpp)
endif()
