# [TEMP] [CHOSEN, not recovered] Content-free shared-interface dispatch checks.
add_executable(bf2_skeleton_debug_check EXCLUDE_FROM_ALL
    runtime.cpp
    "${BF2_ROOT}/Animation/BoneAnimation/Skeleton.cpp"
    "${BF2_ROOT}/Math/Vec3.cpp"
    "${BF2_ROOT}/Math/Mat4.cpp"
    "${BF2_ROOT}/Core/ClassManager.cpp"
    "${BF2_ROOT}/Core/StringUtil.cpp"
    "${BF2_ROOT}/Core/Debug.cpp")
bf2_configure_cpp_target(bf2_skeleton_debug_check)
bf2_set_platform_compat(bf2_skeleton_debug_check)
bf2_set_image(bf2_skeleton_debug_check 1)
target_compile_options(bf2_skeleton_debug_check PRIVATE
    -O2 -ffunction-sections -fdata-sections -fsanitize=vptr -fno-sanitize-recover=vptr)
target_link_options(bf2_skeleton_debug_check PRIVATE -fsanitize=vptr -Wl,--gc-sections)
if(BUILD_TESTING)
    foreach(_case IN ITEMS hierarchy collision)
        add_test(NAME bf2_skeleton_debug_${_case}
            COMMAND bf2_skeleton_debug_check ${_case})
        set_tests_properties(bf2_skeleton_debug_${_case} PROPERTIES TIMEOUT 20)
    endforeach()
endif()
