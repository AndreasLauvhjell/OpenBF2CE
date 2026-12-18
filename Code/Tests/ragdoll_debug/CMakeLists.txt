# [TEMP] [CHOSEN, not recovered] Content-free checks of the shared ragdoll debug path.
cmake_minimum_required(VERSION 3.21)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(BF2RagDollDebug LANGUAGES CXX)
    include(CTest)
endif()
if(MSVC)
    message(FATAL_ERROR "This focused fixture uses POSIX child processes for fault checks")
endif()
get_filename_component(_ragdoll_code "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
foreach(_dedicated IN ITEMS 0 1)
    set(_check bf2_ragdoll_debug_${_dedicated}_check)
    add_executable(${_check} EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_LIST_DIR}/../ragdoll_debug_runtime.cpp"
        "${_ragdoll_code}/BF2/Animation/BoneAnimation/RagDoll.cpp"
        "${_ragdoll_code}/BF2/Animation/BoneAnimation/RagDollTemplate.cpp"
        "${_ragdoll_code}/BF2/Animation/BoneAnimation/Skeleton.cpp"
        "${_ragdoll_code}/BF2/Math/Vec3.cpp"
        "${_ragdoll_code}/BF2/Math/Mat4.cpp"
        "${_ragdoll_code}/BF2/Core/ClassManager.cpp"
        "${_ragdoll_code}/BF2/Core/StringUtil.cpp"
        "${_ragdoll_code}/BF2/Core/Debug.cpp")
    set_target_properties(${_check} PROPERTIES CXX_STANDARD 14 CXX_STANDARD_REQUIRED YES)
    target_compile_definitions(${_check} PRIVATE DEDICATED=${_dedicated} BF2_PLATFORM_POSIX)
    target_compile_options(${_check} PRIVATE -O2 -fno-strict-aliasing -ffp-contract=off
        -fms-extensions -Wno-narrowing -Wno-unknown-pragmas -Wno-multichar
        -ffunction-sections -fdata-sections
        "-include${_ragdoll_code}/BF2/Core/BuildConfig.h"
        "-include${_ragdoll_code}/BF2/Core/PlatformCompat.h")
    # Assert dynamic-type validity even when Clang does not devirtualize the old
    # private queue interface into a pure-virtual call. GCC supports the same check.
    target_compile_options(${_check} PRIVATE -fsanitize=vptr -fno-sanitize-recover=vptr)
    target_link_options(${_check} PRIVATE -fsanitize=vptr)
    if(NOT _dedicated)
        # Match the native client's explicit PE-order geometry providers.
        target_compile_definitions(${_check} PRIVATE BF2_STATIC_PLUGINS=1 _ITERATOR_DEBUG_LEVEL=0)
    endif()
    if(APPLE)
        target_compile_definitions(${_check} PRIVATE _MACOSX)
        target_link_options(${_check} PRIVATE -Wl,-dead_strip)
    else()
        target_compile_definitions(${_check} PRIVATE _LINUX)
        target_link_options(${_check} PRIVATE -Wl,--gc-sections)
    endif()
    if(BUILD_TESTING)
        add_test(NAME ${_check} COMMAND ${_check} +noSound 1)
        set_tests_properties(${_check} PROPERTIES TIMEOUT 20)
    endif()
endforeach()
