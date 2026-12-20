# [TEMP] [CHOSEN, not recovered] Independent x87 instruction cases.
if(UNIX)
    if(Python3_EXECUTABLE)
        add_custom_target(bf2_active_object_tools_check
            COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s tools/tracks -p "test_*.py"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endif()
    add_executable(bf2_active_object_arithmetic_check EXCLUDE_FROM_ALL ../active_object_arithmetic_runtime.cpp)
    bf2_configure_cpp_target(bf2_active_object_arithmetic_check)
    bf2_set_platform_compat(bf2_active_object_arithmetic_check)
    bf2_set_image(bf2_active_object_arithmetic_check 1)
    target_compile_options(bf2_active_object_arithmetic_check PRIVATE -frounding-math)
    add_library(bf2_active_object_soft_headers_check OBJECT EXCLUDE_FROM_ALL ../active_object_soft_headers.cpp)
    bf2_configure_cpp_target(bf2_active_object_soft_headers_check)
    bf2_set_platform_compat(bf2_active_object_soft_headers_check)
    bf2_set_image(bf2_active_object_soft_headers_check 1)
    target_compile_definitions(bf2_active_object_soft_headers_check PRIVATE BF2_TEST_SOFT_EXTENDED=1)
    list(APPEND retail_seam_names active_object_state system_clock)
    add_executable(bf2_active_object_fixture_check EXCLUDE_FROM_ALL active_object_fixture.cpp
        "${bf2_tool_objects_entry}" ${bf2_voipserver_only_sources})
    bf2_configure_cpp_target(bf2_active_object_fixture_check)
    bf2_set_platform_compat(bf2_active_object_fixture_check)
    bf2_set_image(bf2_active_object_fixture_check 1)
    target_compile_definitions(bf2_active_object_fixture_check PRIVATE BF2_MEMORY_BUILD)
    target_link_libraries(bf2_active_object_fixture_check PRIVATE bf2_retail_seam_active_object_state
        bf2_retail_seam_normal_random bf2_retail_seam_system_clock x87_candidate
        bf2_retail_effect_bundle_fixture bf2_recovered
        dice_py Threads::Threads ${CMAKE_DL_LIBS} ${CURSES_LIBRARIES})
    if(APPLE)
        target_link_options(bf2_active_object_fixture_check PRIVATE -Wl,-dead_strip)
    else()
        target_link_options(bf2_active_object_fixture_check PRIVATE -Wl,--gc-sections)
    endif()
endif()
