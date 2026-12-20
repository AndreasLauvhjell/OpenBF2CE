# [TEMP] [CHOSEN, not recovered] Content-free checks against dedicated production objects.
add_executable(bf2_shape_numeric_check EXCLUDE_FROM_ALL
    runtime.cpp
    $<TARGET_OBJECTS:bf2_engine_objects>
    $<TARGET_OBJECTS:bf2_zlib_objects>
    $<TARGET_OBJECTS:bf2_tinyxml_objects>
    $<TARGET_OBJECTS:bf2_gamespy_objects>
    ${bf2_voipserver_only_sources})
bf2_configure_cpp_target(bf2_shape_numeric_check)
bf2_set_platform_compat(bf2_shape_numeric_check)
bf2_set_image(bf2_shape_numeric_check 1)
# Permit fixture seeding and observation without changing the engine declarations.
target_compile_options(bf2_shape_numeric_check PRIVATE -fno-access-control -frounding-math -ffp-contract=off)
target_link_libraries(bf2_shape_numeric_check PRIVATE $<TARGET_PROPERTY:bf2,LINK_LIBRARIES>)
target_link_options(bf2_shape_numeric_check PRIVATE -Wl,--wrap=main
    -Wl,--wrap=_ZN4dice3hfe9WorldPref12getTickCountEv)
if(BUILD_TESTING)
    add_test(NAME bf2_shape_numeric_check COMMAND bf2_shape_numeric_check)
    set_tests_properties(bf2_shape_numeric_check PROPERTIES TIMEOUT 30)
endif()

# Compile the five production TUs with the client selectors, and the two TUs whose
# client-only helpers they call. Dedicated objects supply the remaining engine
# dependencies; exclude the replaced objects entirely.
set(shape_client_sources
    "${BF2_ROOT}/Math/Mat4.cpp"
    "${BF2_ROOT}/Game/Objects/IObject.cpp"
    "${BF2_ROOT}/Game/Objects/Networkables/DestroyableObjectNetworkable.cpp"
    "${BF2_ROOT}/Game/Objects/Game/AreaObject.cpp"
    "${BF2_ROOT}/Game/Objects/GameLogicComp/ArmorGLComp.cpp"
    "${BF2_ROOT}/Game/Objects/Weapons/AmmoComponents/AmmoComp.cpp"
    "${BF2_ROOT}/Game/Objects/Game/GrapplingHookRope.cpp")
add_executable(bf2_shape_numeric_client_check EXCLUDE_FROM_ALL
    runtime.cpp ${shape_client_sources}
    "$<FILTER:$<TARGET_OBJECTS:bf2_engine_objects>,EXCLUDE,/(DestroyableObjectNetworkable|AreaObject|ArmorGLComp|AmmoComp|GrapplingHookRope|Mat4|IObject)\\.cpp\\.o$>"
    $<TARGET_OBJECTS:bf2_zlib_objects>
    $<TARGET_OBJECTS:bf2_tinyxml_objects>
    $<TARGET_OBJECTS:bf2_gamespy_objects>
    ${bf2_voipserver_only_sources})
bf2_configure_cpp_target(bf2_shape_numeric_client_check)
bf2_set_platform_compat(bf2_shape_numeric_client_check)
bf2_set_image(bf2_shape_numeric_client_check 0)
target_compile_options(bf2_shape_numeric_client_check PRIVATE
    -fno-access-control -frounding-math -ffp-contract=off)
target_link_libraries(bf2_shape_numeric_client_check PRIVATE $<TARGET_PROPERTY:bf2,LINK_LIBRARIES>)
target_link_options(bf2_shape_numeric_client_check PRIVATE -Wl,--wrap=main
    -Wl,--wrap=_ZN4dice3hfe9WorldPref12getTickCountEv
    -Wl,--wrap=_ZN4dice3hfe11isDedicatedEv)
if(BUILD_TESTING)
    add_test(NAME bf2_shape_numeric_client_check COMMAND bf2_shape_numeric_client_check)
    set_tests_properties(bf2_shape_numeric_client_check PROPERTIES TIMEOUT 30)
endif()
