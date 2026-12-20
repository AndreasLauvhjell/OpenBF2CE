# [TEMP] [CHOSEN, not recovered] Production object calls in the existing offline replay environment.
if(UNIX)
    add_executable(bf2_library_object_fixture_check EXCLUDE_FROM_ALL library_object_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_library_object_fixture_check)
    bf2_set_platform_compat(bf2_library_object_fixture_check)
    bf2_set_image(bf2_library_object_fixture_check 1)
    target_compile_definitions(bf2_library_object_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_library_object_fixture_check PRIVATE bf2_retail_seam_library_object_state
        bf2_retail_seam_object_motion_state bf2_retail_seam_rope_motion_state
        bf2_retail_effect_bundle_fixture bf2_recovered dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
    if(APPLE)
        target_link_options(bf2_library_object_fixture_check PRIVATE -Wl,-dead_strip)
    else()
        target_link_options(bf2_library_object_fixture_check PRIVATE -Wl,--gc-sections)
    endif()
endif()
