# [TEMP] [CHOSEN, not recovered] Separately compiled retail replay access.
# Archives expose a normal linked body or include one production TU for local access.
# Never add a seam source to a game manifest.
set(retail_seam_names
    collision_culler
    demo_camera
    sound_quality
    terrain_edges
    player_id
    object_predicate
    message_wrappers
    null_nametag
    helicopter_engine
    projectile_attachment
    projectile_update
    detonation_math
    target_position
    laser_target
    sticky_collision
    physics_state
    point_response_state
    response_state
    spring_state
    wing_state
    vehicle_state
    object_flags
    map_list
    object_environment
    python_fields
    memory_allocator
    memory_alloc_info
    memory_trace
    memory_pools
    md5
    combat_area
    bone_animation
    input_console
    deviation_table
    normal_random
    ricochet_random
    penetrate_random
    tracked_friction
    replenishing_state
    follow_basis
    object_tick_state
    config_value_state
)

# [TEMP] [CHOSEN, not recovered] Object tick replay access and x87 oracles.
include("${CMAKE_CURRENT_LIST_DIR}/object_tick_checks.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/object_phase_checks.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/trigger_checks.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/library_checks.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/active_object_checks.cmake")

# [TEMP] [CHOSEN, not recovered] Network-state replay access and x87 oracles.
list(APPEND retail_seam_names soldier_network_state simple_object_network_state
    rotation_network_state engine_network_state camera_network_state projectile_network_state)
if(UNIX)
    add_executable(bf2_network_state_arithmetic_check EXCLUDE_FROM_ALL ../network_state_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_network_state_arithmetic_check)
    bf2_set_platform_compat(bf2_network_state_arithmetic_check)
    bf2_set_image(bf2_network_state_arithmetic_check 1)
    add_executable(bf2_network_state_fixture_check EXCLUDE_FROM_ALL network_state_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_network_state_fixture_check)
    bf2_set_platform_compat(bf2_network_state_fixture_check)
    bf2_set_image(bf2_network_state_fixture_check 1)
    target_compile_definitions(bf2_network_state_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_network_state_fixture_check PRIVATE
        bf2_retail_seam_soldier_network_state bf2_retail_seam_rotation_network_state
        bf2_retail_effect_bundle_fixture bf2_recovered dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
endif()

# [TEMP] [CHOSEN, not recovered] Independent soldier input instruction oracles.
list(APPEND retail_seam_names soldier_motion_state zipline_motion_state spring_codec_state control_point_codec_state)
if(UNIX)
    add_executable(bf2_soldier_motion_arithmetic_check EXCLUDE_FROM_ALL ../soldier_motion_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_soldier_motion_arithmetic_check)
    bf2_set_platform_compat(bf2_soldier_motion_arithmetic_check)
    bf2_set_image(bf2_soldier_motion_arithmetic_check 1)
endif()
if(UNIX)
    list(APPEND retail_seam_names unix_file_info)
endif()

# [TEMP] [CHOSEN, not recovered] Soldier/rotation replay archives and instruction checks.
# [TEMP] [CHOSEN, not recovered] Terrain contact and collision-resolution checks.
if(UNIX)
    add_executable(bf2_soldier_resolution_arithmetic_check EXCLUDE_FROM_ALL ../soldier_resolution_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_soldier_resolution_arithmetic_check)
    bf2_set_platform_compat(bf2_soldier_resolution_arithmetic_check)
    bf2_set_image(bf2_soldier_resolution_arithmetic_check 1)
    # Both accessors use the same private manager state and production definitions.
    add_library(bf2_retail_seam_soldier_resolution_state INTERFACE)
    target_link_libraries(bf2_retail_seam_soldier_resolution_state INTERFACE bf2_retail_seam_collision_culler)
    foreach(name terrain_contact_state rotation_sound_state rotation_axis_state)
        add_library(bf2_retail_seam_${name} STATIC EXCLUDE_FROM_ALL ${name}.cpp)
        list(APPEND retail_seam_targets bf2_retail_seam_${name})
        foreach(property COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES INCLUDE_DIRECTORIES)
            set_property(TARGET bf2_retail_seam_${name} PROPERTY ${property}
                $<TARGET_PROPERTY:bf2_engine_objects,${property}>)
        endforeach()
        target_link_libraries(bf2_retail_seam_${name} PUBLIC bf2_recovered)
        if(APPLE)
            target_link_options(bf2_retail_seam_${name} INTERFACE -Wl,-dead_strip)
        else()
            target_link_options(bf2_retail_seam_${name} INTERFACE -Wl,--gc-sections)
        endif()
    endforeach()
    add_executable(bf2_terrain_contact_fixture_check EXCLUDE_FROM_ALL terrain_contact_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_terrain_contact_fixture_check)
    bf2_set_platform_compat(bf2_terrain_contact_fixture_check)
    bf2_set_image(bf2_terrain_contact_fixture_check 1)
    target_compile_definitions(bf2_terrain_contact_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_terrain_contact_fixture_check PRIVATE bf2_retail_seam_terrain_contact_state
        bf2_retail_seam_soldier_resolution_state bf2_retail_seam_collision_culler
        bf2_recovered dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
    if(APPLE)
        target_link_options(bf2_terrain_contact_fixture_check PRIVATE -Wl,-dead_strip)
    else()
        target_link_options(bf2_terrain_contact_fixture_check PRIVATE -Wl,--gc-sections)
    endif()
endif()
set(soldier_replay_names soldier_node_state soldier_contact_state soldier_movement_state
    soldier_animation_state rotation_limits_state parachute_state)
set(soldier_replay_targets)
# [TEMP] [CHOSEN, not recovered] Collision replay access and independent x87 oracles.
list(APPEND soldier_replay_names soldier_collision_state soldier_tick_state)
if(UNIX)
    add_executable(bf2_soldier_contact_arithmetic_check EXCLUDE_FROM_ALL ../soldier_contact_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_soldier_contact_arithmetic_check)
    bf2_set_platform_compat(bf2_soldier_contact_arithmetic_check)
    bf2_set_image(bf2_soldier_contact_arithmetic_check 1)
endif()
foreach(name IN LISTS soldier_replay_names)
    set(target bf2_retail_seam_${name})
    add_library(${target} STATIC EXCLUDE_FROM_ALL ${name}.cpp)
    list(APPEND soldier_replay_targets ${target})
    foreach(property COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES INCLUDE_DIRECTORIES)
        set_property(TARGET ${target} PROPERTY ${property}
            $<TARGET_PROPERTY:bf2_engine_objects,${property}>)
    endforeach()
    set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY
        $<TARGET_GENEX_EVAL:bf2_engine_objects,$<TARGET_PROPERTY:bf2_engine_objects,MSVC_RUNTIME_LIBRARY>>)
    target_link_libraries(${target} PUBLIC bf2_recovered)
    if(APPLE)
        target_link_options(${target} INTERFACE -Wl,-dead_strip)
    elseif(UNIX)
        target_link_options(${target} INTERFACE -Wl,--gc-sections)
    endif()
endforeach()
list(APPEND retail_seam_targets ${soldier_replay_targets})
if(UNIX)
    add_executable(bf2_soldier_arithmetic_check EXCLUDE_FROM_ALL ../soldier_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_soldier_arithmetic_check)
    bf2_set_platform_compat(bf2_soldier_arithmetic_check)
    bf2_set_image(bf2_soldier_arithmetic_check 1)
    add_executable(bf2_soldier_fixture_check EXCLUDE_FROM_ALL soldier_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_soldier_fixture_check)
    bf2_set_platform_compat(bf2_soldier_fixture_check)
    bf2_set_image(bf2_soldier_fixture_check 1)
    target_compile_definitions(bf2_soldier_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_soldier_fixture_check PRIVATE ${soldier_replay_targets} bf2_retail_effect_bundle_fixture
        bf2_recovered dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
endif()

# [TEMP] [CHOSEN, not recovered] History-return and remaining state-codec replay.
list(APPEND retail_seam_names history_network_state)
if(UNIX)
    add_executable(bf2_state_history_arithmetic_check EXCLUDE_FROM_ALL ../state_history_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_state_history_arithmetic_check)
    bf2_set_platform_compat(bf2_state_history_arithmetic_check)
    bf2_set_image(bf2_state_history_arithmetic_check 1)
    add_executable(bf2_history_network_fixture_check EXCLUDE_FROM_ALL history_network_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_history_network_fixture_check)
    bf2_set_platform_compat(bf2_history_network_fixture_check)
    bf2_set_image(bf2_history_network_fixture_check 1)
    target_compile_definitions(bf2_history_network_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_history_network_fixture_check PRIVATE bf2_retail_seam_history_network_state
        bf2_retail_seam_soldier_network_state bf2_retail_effect_bundle_fixture
        bf2_recovered dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
endif()

# [TEMP] [CHOSEN, not recovered] Exit/trigger and wind replay access and ELF instruction oracles.
list(APPEND retail_seam_names exit_state parachute_trigger_state wind_affector_state
    zipline_input_state ladder_input_state grapple_input_state mission_state zipline_deployment_state ragdoll_constraint_state)
if(UNIX)
    add_executable(bf2_exit_wind_arithmetic_check EXCLUDE_FROM_ALL ../exit_wind_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_exit_wind_arithmetic_check)
    bf2_set_platform_compat(bf2_exit_wind_arithmetic_check)
    bf2_set_image(bf2_exit_wind_arithmetic_check 1)
    add_executable(bf2_deployment_arithmetic_check EXCLUDE_FROM_ALL ../deployment_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_deployment_arithmetic_check)
    bf2_set_platform_compat(bf2_deployment_arithmetic_check)
    bf2_set_image(bf2_deployment_arithmetic_check 1)
    target_link_libraries(bf2_deployment_arithmetic_check PRIVATE x87_candidate)
    add_executable(bf2_ragdoll_arithmetic_check EXCLUDE_FROM_ALL ../ragdoll_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_ragdoll_arithmetic_check)
    bf2_set_platform_compat(bf2_ragdoll_arithmetic_check)
    bf2_set_image(bf2_ragdoll_arithmetic_check 1)
    add_executable(bf2_exit_wind_fixture_check EXCLUDE_FROM_ALL exit_wind_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_exit_wind_fixture_check)
    bf2_set_platform_compat(bf2_exit_wind_fixture_check)
    bf2_set_image(bf2_exit_wind_fixture_check 1)
    target_compile_definitions(bf2_exit_wind_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_exit_wind_fixture_check PRIVATE bf2_retail_seam_exit_state
        bf2_retail_seam_parachute_trigger_state bf2_retail_seam_wind_affector_state
        bf2_retail_seam_zipline_input_state bf2_retail_seam_ladder_input_state bf2_retail_seam_grapple_input_state
        bf2_retail_seam_mission_state bf2_retail_seam_zipline_deployment_state bf2_retail_seam_ragdoll_constraint_state
        bf2_retail_effect_bundle_fixture bf2_recovered dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
endif()

# [TEMP] [CHOSEN, not recovered] Traversal and rope impulse instruction cases.
list(APPEND retail_seam_names ladder_traversal_state rope_force_state zipline_traversal_state zipline_update_state
    template_geometry_state simple_template_script grapple_traversal_state host_rotation_state)
if(UNIX)
    target_sources(bf2_soldier_arithmetic_check PRIVATE ../soldier_traversal_arithmetic_runtime.cpp)
    get_target_property(exit_wind_libraries bf2_exit_wind_fixture_check LINK_LIBRARIES)
    set_property(TARGET bf2_exit_wind_fixture_check PROPERTY LINK_LIBRARIES
        bf2_retail_seam_host_rotation_state bf2_retail_seam_template_geometry_state ${exit_wind_libraries})
endif()

# [TEMP] [CHOSEN, not recovered] Object-motion replay and independent instruction cases.
list(APPEND retail_seam_names object_motion_state rope_motion_state ragdoll_simulation_state)
if(UNIX)
    target_sources(bf2_soldier_arithmetic_check PRIVATE ../object_motion_arithmetic_runtime.cpp)
    add_executable(bf2_object_motion_fixture_check EXCLUDE_FROM_ALL object_motion_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_object_motion_fixture_check)
    bf2_set_platform_compat(bf2_object_motion_fixture_check)
    bf2_set_image(bf2_object_motion_fixture_check 1)
    target_compile_definitions(bf2_object_motion_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_object_motion_fixture_check PRIVATE bf2_retail_seam_object_motion_state
        bf2_retail_seam_rope_motion_state bf2_retail_seam_ragdoll_simulation_state
        bf2_retail_effect_bundle_fixture bf2_recovered dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
endif()

list(APPEND retail_seam_names library_object_state)
foreach(name IN LISTS retail_seam_names)
    set(target bf2_retail_seam_${name})
    add_library(${target} STATIC EXCLUDE_FROM_ALL ${name}.cpp)
    list(APPEND retail_seam_targets ${target})
    if(name MATCHES "^memory_")
        # The independent Memory image is configured by bf2_memory_configure.
        set(production bf2_memory_internal)
    else()
        set(production bf2_engine_objects)
        target_link_libraries(${target} PUBLIC bf2_recovered)
    endif()
    # Refer to the production target, including configuration-dependent flags.
    # Never duplicate image/STL/plugin/sanitizer definitions in this test image.
    target_compile_definitions(${target} PRIVATE $<TARGET_PROPERTY:${production},COMPILE_DEFINITIONS>)
    target_compile_options(${target} PRIVATE $<TARGET_PROPERTY:${production},COMPILE_OPTIONS>)
    target_compile_features(${target} PRIVATE $<TARGET_PROPERTY:${production},COMPILE_FEATURES>)
    target_include_directories(${target} PRIVATE $<TARGET_PROPERTY:${production},INCLUDE_DIRECTORIES>)
    set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY
        $<TARGET_GENEX_EVAL:${production},$<TARGET_PROPERTY:${production},MSVC_RUNTIME_LIBRARY>>)
    if(NOT MSVC)
        if(APPLE)
            target_link_options(${target} INTERFACE -Wl,-dead_strip)
        else()
            target_link_options(${target} INTERFACE -Wl,--gc-sections)
        endif()
    endif()
endforeach()

# All allocator symbols live in a test-only namespace, including dependencies.
# This keeps the engine's two same-named memory instrumentation hooks independent.
add_library(bf2_retail_memory_support STATIC EXCLUDE_FROM_ALL
    memory_callstack.cpp memory_histogram.cpp memory_threading.cpp)
foreach(property COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES INCLUDE_DIRECTORIES)
    set_property(TARGET bf2_retail_memory_support PROPERTY ${property}
        $<TARGET_PROPERTY:bf2_memory_internal,${property}>)
endforeach()
set_property(TARGET bf2_retail_memory_support PROPERTY MSVC_RUNTIME_LIBRARY
    $<TARGET_GENEX_EVAL:bf2_memory_internal,$<TARGET_PROPERTY:bf2_memory_internal,MSVC_RUNTIME_LIBRARY>>)
if(WIN32)
    target_link_libraries(bf2_retail_memory_support PUBLIC kernel32 user32)
else()
    target_link_libraries(bf2_retail_memory_support PUBLIC Threads::Threads)
endif()
foreach(name memory_allocator memory_alloc_info memory_trace memory_pools)
    target_link_libraries(bf2_retail_seam_${name} PUBLIC bf2_retail_memory_support)
endforeach()
add_custom_target(bf2_retail_seams DEPENDS ${retail_seam_targets})

add_library(bf2_retail_effect_bundle_fixture STATIC EXCLUDE_FROM_ALL effect_bundle_fixture.cpp)
foreach(property COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES INCLUDE_DIRECTORIES)
    set_property(TARGET bf2_retail_effect_bundle_fixture PROPERTY ${property}
        $<TARGET_PROPERTY:bf2_engine_objects,${property}>)
endforeach()
set_property(TARGET bf2_retail_effect_bundle_fixture PROPERTY MSVC_RUNTIME_LIBRARY
    $<TARGET_GENEX_EVAL:bf2_engine_objects,$<TARGET_PROPERTY:bf2_engine_objects,MSVC_RUNTIME_LIBRARY>>)
target_link_libraries(bf2_retail_effect_bundle_fixture PUBLIC bf2_recovered)
add_dependencies(bf2_retail_seams bf2_retail_effect_bundle_fixture)

add_library(bf2_retail_sampler_fixture STATIC EXCLUDE_FROM_ALL sampler_fixture.cpp)
foreach(property COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES INCLUDE_DIRECTORIES)
    set_property(TARGET bf2_retail_sampler_fixture PROPERTY ${property}
        $<TARGET_PROPERTY:bf2_engine_objects,${property}>)
endforeach()
set_property(TARGET bf2_retail_sampler_fixture PROPERTY MSVC_RUNTIME_LIBRARY
    $<TARGET_GENEX_EVAL:bf2_engine_objects,$<TARGET_PROPERTY:bf2_engine_objects,MSVC_RUNTIME_LIBRARY>>)
target_link_libraries(bf2_retail_sampler_fixture PUBLIC bf2_retail_effect_bundle_fixture)
add_dependencies(bf2_retail_seams bf2_retail_sampler_fixture)

# Access-only fixture objects call the archive's real component definitions.
add_library(bf2_retail_component_fixture STATIC EXCLUDE_FROM_ALL
    ammo_state.cpp weapon_heat.cpp target_state.cpp soldier_deviation_state.cpp multi_fire_state.cpp
    weapon_recoil_state.cpp follow_state.cpp thrown_state.cpp detonation_state.cpp spawn_height.cpp component_callbacks.cpp
    movement_state.cpp force_state.cpp response_fixture.cpp traversal_state.cpp)
foreach(property COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES INCLUDE_DIRECTORIES)
    set_property(TARGET bf2_retail_component_fixture PROPERTY ${property}
        $<TARGET_PROPERTY:bf2_engine_objects,${property}>)
endforeach()
set_property(TARGET bf2_retail_component_fixture PROPERTY MSVC_RUNTIME_LIBRARY
    $<TARGET_GENEX_EVAL:bf2_engine_objects,$<TARGET_PROPERTY:bf2_engine_objects,MSVC_RUNTIME_LIBRARY>>)
target_link_libraries(bf2_retail_component_fixture PUBLIC bf2_retail_sampler_fixture)
add_dependencies(bf2_retail_seams bf2_retail_component_fixture)

if(UNIX)
    add_executable(bf2_client_float_check EXCLUDE_FROM_ALL ../client_float_runtime.cpp)
    bf2_configure_cpp_target(bf2_client_float_check)
    bf2_set_platform_compat(bf2_client_float_check)
    bf2_set_image(bf2_client_float_check 0)
    # Numeric-only check: no engine archive, static registrations or server entry point.
    add_executable(bf2_tick_conversion_check EXCLUDE_FROM_ALL ../tick_conversion_runtime.cpp)
    bf2_configure_cpp_target(bf2_tick_conversion_check)
    bf2_set_platform_compat(bf2_tick_conversion_check)
    bf2_set_image(bf2_tick_conversion_check 1)
    target_include_directories(bf2_tick_conversion_check PRIVATE "${BF2_ROOT}")
    # Numeric-only production Math and drag helpers; no server entry point or engine services.
    add_executable(bf2_per_tick_arithmetic_check EXCLUDE_FROM_ALL ../per_tick_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_per_tick_arithmetic_check)
    bf2_set_platform_compat(bf2_per_tick_arithmetic_check)
    bf2_set_image(bf2_per_tick_arithmetic_check 1)
    target_link_libraries(bf2_per_tick_arithmetic_check PRIVATE bf2_recovered x87_candidate)
    add_executable(bf2_response_arithmetic_check EXCLUDE_FROM_ALL ../response_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_response_arithmetic_check)
    bf2_set_platform_compat(bf2_response_arithmetic_check)
    bf2_set_image(bf2_response_arithmetic_check 1)
    foreach(image server aidll)
        set(target bf2_${image}_math_check)
        add_executable(${target} EXCLUDE_FROM_ALL ../math_image_runtime.cpp triangle_aabb_state.cpp
            ../../BF2/Math/Mat4.cpp ../../BF2/Math/Mat3.cpp ../../BF2/Math/Vec3.cpp
            ../../BF2/Math/Intersect.cpp ../../BF2/Math/Plane3.cpp ../../BF2/Math/LocalBoundingBox.cpp
            ../../BF2/Math/Frustum.cpp)
        bf2_configure_cpp_target(${target})
        bf2_set_platform_compat(${target})
        bf2_set_image(${target} 1)
        target_link_libraries(${target} PRIVATE x87_candidate)
        if(APPLE)
            target_link_options(${target} PRIVATE -Wl,-dead_strip)
        else()
            target_compile_options(${target} PRIVATE -ffunction-sections -fdata-sections)
            target_link_options(${target} PRIVATE -Wl,--gc-sections)
        endif()
        if(image STREQUAL "aidll")
            target_compile_definitions(${target} PRIVATE BF2_IMAGE_AIDLL=1)
        else()
            target_sources(${target} PRIVATE ../../BF2/Math/Quat.cpp)
        endif()
        set(library_target bf2_${image}_math_library_check)
        add_executable(${library_target} EXCLUDE_FROM_ALL ../math_library_runtime.cpp
            ../../BF2/Math/Mat4.cpp ../../BF2/Math/Vec3.cpp ../../BF2/Math/LocalBoundingBox.cpp
            ../../BF2/Math/Intersect.cpp ../../BF2/Math/Plane3.cpp ../../BF2/Math/Frustum.cpp)
        bf2_configure_cpp_target(${library_target})
        bf2_set_platform_compat(${library_target})
        bf2_set_image(${library_target} 1)
        target_compile_options(${library_target} PRIVATE -frounding-math)
        target_link_libraries(${library_target} PRIVATE x87_candidate)
        if(APPLE)
            target_link_options(${library_target} PRIVATE -Wl,-dead_strip)
        else()
            target_compile_options(${library_target} PRIVATE -ffunction-sections -fdata-sections)
            target_link_options(${library_target} PRIVATE -Wl,--gc-sections)
        endif()
        if(image STREQUAL "aidll")
            target_compile_definitions(${library_target} PRIVATE BF2_IMAGE_AIDLL=1)
        else()
            target_sources(${library_target} PRIVATE ../../BF2/Math/Quat.cpp ../../BF2/Physics/GeomUtil.cpp
                ../../BF2/Game/Objects/Game/CommanderToolsManager.cpp ../../BF2/Physics/CollisionMeshTemplate.cpp
                ../../BF2/Physics/Bsp.cpp ../../BF2/Physics/BspV8.cpp ../line_distance_reference.cpp)
            target_sources(${library_target} PRIVATE ../../BF2/Animation/BoneAnimation/Skeleton.cpp
                ../../BF2/Animation/BoneAnimation/Ik2bSolver/Ik2bSolver.cpp
                ../../BF2/Animation/BoneAnimation/Ik2bSolver/AwPoint.cpp
                ../../BF2/Animation/BoneAnimation/Ik2bSolver/AwVector.cpp
                ../../BF2/Animation/BoneAnimation/Ik2bSolver/AwQuaternion.cpp)
        endif()
    endforeach()
endif()

if(UNIX)
    add_executable(bf2_retail_access_check EXCLUDE_FROM_ALL access_check.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_retail_access_check)
    bf2_set_platform_compat(bf2_retail_access_check)
    bf2_set_image(bf2_retail_access_check 1)
    target_compile_definitions(bf2_retail_access_check PRIVATE BF2_MEMORY_BUILD)
    # Keep consumers before ncurses: Linux --as-needed otherwise drops it before the archive's status monitor.
    target_link_libraries(bf2_retail_access_check PRIVATE ${retail_seam_targets} bf2_retail_component_fixture bf2_retail_sampler_fixture bf2_retail_effect_bundle_fixture bf2_retail_memory_support bf2_recovered
        dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
    if(BUILD_TESTING)
        if(APPLE)
            # Match the offline server-fixture policy even though this entry opens no sockets.
            add_test(NAME bf2_retail_access_check COMMAND /usr/bin/sandbox-exec
                -D "REFERENCE=$ENV{HOME}/Applications"
                -f "${CMAKE_SOURCE_DIR}/Code/Tests/macos_stage1a/offline.sb"
                /usr/bin/env "DYLD_LIBRARY_PATH=${CMAKE_BINARY_DIR}/bin_macos"
                $<TARGET_FILE:bf2_retail_access_check> +port 16890 +noSound 1)
        else()
            add_test(NAME bf2_retail_access_check COMMAND bf2_retail_access_check)
        endif()
    endif()
endif()

# [TEMP] [CHOSEN, not recovered] Terrain-ray and narrowed root-fallback checks.
if(UNIX)
    target_sources(bf2_soldier_arithmetic_check PRIVATE ../heightmap_ray_arithmetic_runtime.cpp)
    set_source_files_properties(../heightmap_ray_arithmetic_runtime.cpp PROPERTIES COMPILE_OPTIONS -frounding-math)
    foreach(root_check bf2_root_fallback_check bf2_soft_root_fallback_check)
        add_executable(${root_check} EXCLUDE_FROM_ALL ../root_fallback_runtime.cpp)
        bf2_configure_cpp_target(${root_check})
        bf2_set_platform_compat(${root_check})
        bf2_set_image(${root_check} 1)
        target_compile_options(${root_check} PRIVATE -frounding-math)
    endforeach()
    target_compile_definitions(bf2_soft_root_fallback_check PRIVATE BF2_TEST_SOFT_EXTENDED)
    add_library(bf2_retail_seam_heightmap_ray_state STATIC EXCLUDE_FROM_ALL heightmap_ray_state.cpp)
    foreach(property COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES INCLUDE_DIRECTORIES)
        set_property(TARGET bf2_retail_seam_heightmap_ray_state PROPERTY ${property}
            $<TARGET_PROPERTY:bf2_engine_objects,${property}>)
    endforeach()
    target_link_libraries(bf2_retail_seam_heightmap_ray_state PUBLIC bf2_retail_seam_terrain_contact_state)
    add_dependencies(bf2_retail_seams bf2_retail_seam_heightmap_ray_state)
    add_executable(bf2_heightmap_ray_fixture_check EXCLUDE_FROM_ALL heightmap_ray_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_heightmap_ray_fixture_check)
    bf2_set_platform_compat(bf2_heightmap_ray_fixture_check)
    bf2_set_image(bf2_heightmap_ray_fixture_check 1)
    target_compile_definitions(bf2_heightmap_ray_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_heightmap_ray_fixture_check PRIVATE bf2_retail_seam_heightmap_ray_state
        bf2_retail_seam_terrain_contact_state bf2_recovered dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
    if(APPLE)
        target_link_options(bf2_heightmap_ray_fixture_check PRIVATE -Wl,-dead_strip)
    else()
        target_link_options(bf2_heightmap_ray_fixture_check PRIVATE -Wl,--gc-sections)
    endif()
endif()

# [TEMP] [CHOSEN, not recovered] Vehicle projections and constraint-distance oracles.
if(UNIX)
    target_sources(bf2_soldier_arithmetic_check PRIVATE ../vehicle_constraint_arithmetic_runtime.cpp)
    set_source_files_properties(../vehicle_constraint_arithmetic_runtime.cpp PROPERTIES COMPILE_OPTIONS -frounding-math)
endif()
