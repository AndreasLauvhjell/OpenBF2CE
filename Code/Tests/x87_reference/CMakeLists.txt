# [TEMP] [CHOSEN, not recovered] Independent oracle checks, without runtime services.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.21)
    project(X87Reference LANGUAGES CXX)
    enable_testing()
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
endif()

# Inside the engine build every target here uses the engine's runtime library, so the oracle
# library links with the engine-configured checks under MSVC.
if(MSVC AND COMMAND bf2_use_static_msvc_runtime)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()

# Direct engine-source copies also support portable and cross-architecture checks.
# Do not link the enclosing build's native archive into a cross-architecture copy.
function(x87_set_engine_image target)
    if(COMMAND bf2_configure_cpp_target)
        bf2_configure_cpp_target(${target})
        bf2_set_platform_compat(${target})
    else()
        target_compile_features(${target} PRIVATE cxx_std_14)
    endif()
    target_compile_definitions(${target} PRIVATE DEDICATED=1)
    if(MSVC)
        target_compile_options(${target} PRIVATE "/FI${CMAKE_CURRENT_SOURCE_DIR}/../../BF2/Core/BuildConfig.h")
    else()
        target_compile_options(${target} PRIVATE "-include${CMAKE_CURRENT_SOURCE_DIR}/../../BF2/Core/BuildConfig.h")
    endif()
endfunction()
if(NOT TARGET bf2_x87_transcendental)
    add_library(bf2_x87_transcendental STATIC EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_SOURCE_DIR}/../../BF2/Platform/X87Transcendental.cpp")
    x87_set_engine_image(bf2_x87_transcendental)
endif()
add_library(x87_candidate STATIC EXCLUDE_FROM_ALL candidate.cpp)
target_compile_features(x87_candidate PUBLIC cxx_std_14)
add_executable(x87_candidate_check EXCLUDE_FROM_ALL check.cpp host.cpp corpus.cpp)
target_link_libraries(x87_candidate_check PRIVATE x87_candidate)
add_test(NAME x87_candidate_check COMMAND x87_candidate_check 100)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64|i.86)$" AND NOT MSVC)
    add_executable(x87_reference_probe EXCLUDE_FROM_ALL probe.cpp host.cpp corpus.cpp)
    target_link_libraries(x87_reference_probe PRIVATE x87_candidate)
endif()

# [TEMP] [CHOSEN, not recovered] Cost and power-step diagnostics.
add_executable(x87_candidate_cost EXCLUDE_FROM_ALL cost.cpp host.cpp corpus.cpp)
target_link_libraries(x87_candidate_cost PRIVATE x87_candidate)
add_executable(x87_power_trace EXCLUDE_FROM_ALL power_trace.cpp host.cpp corpus.cpp)
target_link_libraries(x87_power_trace PRIVATE x87_candidate)

# [TEMP] [CHOSEN, not recovered] Production evaluator copies linked to the test-only oracle.
add_executable(x87_generate_fast_tables EXCLUDE_FROM_ALL generate_fast_tables.cpp)
target_compile_features(x87_generate_fast_tables PRIVATE cxx_std_14)
foreach(variant fast fast_portable)
    add_library(x87_${variant} STATIC EXCLUDE_FROM_ALL fast.cpp
        "${CMAKE_CURRENT_SOURCE_DIR}/../../BF2/Platform/X87Transcendental.cpp")
    target_compile_features(x87_${variant} PUBLIC cxx_std_14)
    x87_set_engine_image(x87_${variant})
    add_executable(x87_${variant}_check EXCLUDE_FROM_ALL fast_check.cpp host.cpp corpus.cpp)
    x87_set_engine_image(x87_${variant}_check)
    target_compile_definitions(x87_${variant}_check PRIVATE BF2_TEST_ENGINE_TRANSCENDENTAL)
    target_link_libraries(x87_${variant}_check PRIVATE x87_${variant} x87_candidate)
    add_test(NAME x87_${variant}_check COMMAND x87_${variant}_check self)
endforeach()
target_compile_definitions(x87_fast_portable PRIVATE X87_FAST_PORTABLE BF2_X87_PORTABLE)
# The production value path has no dependency on x87_candidate. Only this adapter/check does.
foreach(variant engine engine_portable engine_wide)
    add_executable(x87_${variant}_check EXCLUDE_FROM_ALL fast_check.cpp fast.cpp
        host.cpp corpus.cpp "${CMAKE_CURRENT_SOURCE_DIR}/../../BF2/Platform/X87Transcendental.cpp")
    x87_set_engine_image(x87_${variant}_check)
    target_compile_definitions(x87_${variant}_check PRIVATE BF2_TEST_ENGINE_TRANSCENDENTAL)
    target_link_libraries(x87_${variant}_check PRIVATE x87_candidate)
    add_test(NAME x87_${variant}_check COMMAND x87_${variant}_check self)
endforeach()
target_compile_definitions(x87_engine_portable_check PRIVATE BF2_X87_PORTABLE)
target_compile_definitions(x87_engine_wide_check PRIVATE BF2_TEST_X87_FORCE_WIDE)
foreach(variant library_helpers library_helpers_soft)
    add_executable(x87_${variant}_check EXCLUDE_FROM_ALL library_helpers_check.cpp corpus.cpp)
    x87_set_engine_image(x87_${variant}_check)
    target_link_libraries(x87_${variant}_check PRIVATE x87_candidate bf2_x87_transcendental)
endforeach()
target_compile_definitions(x87_library_helpers_soft_check PRIVATE BF2_TEST_SOFT_EXTENDED)
add_executable(x87_domain_fallback_check EXCLUDE_FROM_ALL domain_fallback_check.cpp)
x87_set_engine_image(x87_domain_fallback_check)
target_link_libraries(x87_domain_fallback_check PRIVATE bf2_x87_transcendental)
add_test(NAME x87_domain_fallback_check COMMAND x87_domain_fallback_check)
add_custom_target(x87_engine_tables_check
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/check_tables.py" "$<TARGET_FILE:x87_generate_fast_tables>"
    DEPENDS x87_generate_fast_tables)
if(APPLE)
    add_executable(x87_fast_arm64_check EXCLUDE_FROM_ALL
        fast_check.cpp fast.cpp candidate.cpp host.cpp corpus.cpp
        "${CMAKE_CURRENT_SOURCE_DIR}/../../BF2/Platform/X87Transcendental.cpp")
    target_compile_features(x87_fast_arm64_check PRIVATE cxx_std_14)
    target_compile_definitions(x87_fast_arm64_check PRIVATE BF2_TEST_ENGINE_TRANSCENDENTAL)
    x87_set_engine_image(x87_fast_arm64_check)
    set_property(TARGET x87_fast_arm64_check PROPERTY OSX_ARCHITECTURES arm64)
endif()
