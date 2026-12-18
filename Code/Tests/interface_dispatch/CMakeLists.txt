# [TEMP] [CHOSEN, not recovered] Synthetic providers for dedicated interface calls.
# Link the production objects unchanged; wrap only the executable entry point.
add_executable(bf2_interface_dispatch_check EXCLUDE_FROM_ALL
    runtime.cpp
    $<TARGET_OBJECTS:bf2_engine_objects>
    $<TARGET_OBJECTS:bf2_zlib_objects>
    $<TARGET_OBJECTS:bf2_tinyxml_objects>
    $<TARGET_OBJECTS:bf2_gamespy_objects>
    ${bf2_voipserver_only_sources})
bf2_configure_cpp_target(bf2_interface_dispatch_check)
bf2_set_platform_compat(bf2_interface_dispatch_check)
bf2_set_image(bf2_interface_dispatch_check 1)
target_link_libraries(bf2_interface_dispatch_check PRIVATE $<TARGET_PROPERTY:bf2,LINK_LIBRARIES>)
target_link_options(bf2_interface_dispatch_check PRIVATE -Wl,--wrap=main)
if(BUILD_TESTING)
    foreach(_case IN ITEMS text particle projectile culler portal)
        add_test(NAME bf2_interface_dispatch_${_case}
            COMMAND bf2_interface_dispatch_check ${_case})
        set_tests_properties(bf2_interface_dispatch_${_case} PROPERTIES TIMEOUT 20)
    endforeach()
endif()
