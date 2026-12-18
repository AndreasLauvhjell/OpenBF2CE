# [TEMP] [CHOSEN, not recovered] Content-free client debug dispatch fixtures.
cmake_minimum_required(VERSION 3.21)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(BF2DebugTextTerrainDispatch LANGUAGES CXX)
    include(CTest)
endif()
if(NOT APPLE)
    message(FATAL_ERROR "This fixture uses the macOS aborting link-stub generator")
endif()
find_package(Python3 COMPONENTS Interpreter REQUIRED)
get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(_bf2 "${_root}/Code/BF2")
set(_generated "${CMAKE_CURRENT_BINARY_DIR}/fakes.h")
add_custom_command(OUTPUT "${_generated}"
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_LIST_DIR}/fakes.py" "${_bf2}" "${_generated}"
    DEPENDS fakes.py "${_bf2}/Geom/Terrain.h" "${_bf2}/Game/IGame.h"
        "${_bf2}/RendMisc/IRenderer.h" "${_bf2}/RendMisc/IRenderView.h")
add_library(bf2_debug_text_terrain_dispatch_objects OBJECT EXCLUDE_FROM_ALL
    runtime.cpp "${_generated}"
    "${_bf2}/Sound/BfSound.cpp"
    "${_bf2}/Sound/NullSound.cpp"
    "${_bf2}/Game/DistributedLightRenderer/DistributedLightRenderer.cpp"
    "${_bf2}/Core/ClassManager.cpp"
    "${_bf2}/Core/Debug.cpp"
    "${_bf2}/Core/StringUtil.cpp"
    "${_bf2}/Core/ConsoleObjectBase.cpp"
    "${_bf2}/Math/Mat4.cpp")
set(_stubs "${CMAKE_CURRENT_BINARY_DIR}/link_stubs.cpp")
add_custom_command(OUTPUT "${_stubs}"
    COMMAND "${Python3_EXECUTABLE}" -I "${_root}/tools/macos/link_stubs.py"
        "${_stubs}" $<TARGET_OBJECTS:bf2_debug_text_terrain_dispatch_objects>
    DEPENDS bf2_debug_text_terrain_dispatch_objects $<TARGET_OBJECTS:bf2_debug_text_terrain_dispatch_objects>
        "${_root}/tools/macos/link_stubs.py"
    COMMAND_EXPAND_LISTS)
add_executable(bf2_debug_text_terrain_dispatch_check EXCLUDE_FROM_ALL
    $<TARGET_OBJECTS:bf2_debug_text_terrain_dispatch_objects> "${_stubs}")
option(BF2_DEBUG_TEXT_TERRAIN_DISPATCH_VPTR "Check fixture dynamic types at virtual calls" ON)
foreach(_target IN ITEMS bf2_debug_text_terrain_dispatch_objects bf2_debug_text_terrain_dispatch_check)
    set_target_properties(${_target} PROPERTIES CXX_STANDARD 14 CXX_STANDARD_REQUIRED YES)
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}"
        "${_bf2}/Platform/Gfx/MacInclude" "${_bf2}/Platform/Gfx/Include")
    target_compile_definitions(${_target} PRIVATE DEDICATED=0 BF2_PLATFORM_POSIX _MACOSX
        BF2_STATIC_PLUGINS=1 _ITERATOR_DEBUG_LEVEL=0)
    target_compile_options(${_target} PRIVATE -O2 -fno-strict-aliasing -ffp-contract=off
        -fms-extensions -Wno-narrowing -Wno-unknown-pragmas -Wno-multichar
        -ffunction-sections -fdata-sections
        "-include${_bf2}/Core/BuildConfig.h" "-include${_bf2}/Core/PlatformCompat.h")
    if(BF2_DEBUG_TEXT_TERRAIN_DISPATCH_VPTR)
        target_compile_options(${_target} PRIVATE -fsanitize=vptr -fno-sanitize-recover=vptr)
    endif()
endforeach()
target_link_options(bf2_debug_text_terrain_dispatch_check PRIVATE -Wl,-dead_strip)
if(BF2_DEBUG_TEXT_TERRAIN_DISPATCH_VPTR)
    target_link_options(bf2_debug_text_terrain_dispatch_check PRIVATE -fsanitize=vptr)
endif()
if(BUILD_TESTING)
    foreach(_case IN ITEMS stats sources lighttext terrain)
        add_test(NAME bf2_debug_text_terrain_dispatch_${_case}
            COMMAND bf2_debug_text_terrain_dispatch_check ${_case} +noSound 1)
        set_tests_properties(bf2_debug_text_terrain_dispatch_${_case} PROPERTIES TIMEOUT 20)
    endforeach()
endif()
