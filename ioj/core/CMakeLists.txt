add_dependencies(ioj game-version)
set(core_sources
  src/fixed_tick.cpp
  "${IOJ_GAME_VERSION_DIR}/game_version.cpp"
  src/rotator_math.cpp
  src/transform3f.cpp
  src/files.cpp
  src/paths.cpp
  src/require.cpp
  src/rotator3d.cpp
  src/display_name.cpp
  src/trigonometry.cpp
  src/frame_memory_resource.cpp
  src/bump_resource.cpp
  src/projectile_intercept.cpp
  src/structural_diff.cpp
)
target_sources(ioj
  PRIVATE
    ${core_sources}
)

ioj_unreal_avx2_sources(${core_sources})

set_source_files_properties(
  src/files.cpp
  src/frame_memory_resource.cpp
  src/bump_resource.cpp
  src/require.cpp
  TARGET_DIRECTORY ioj
  PROPERTIES
    SKIP_UNITY_BUILD_INCLUSION ON
)

add_executable(ioj-core-tests)
target_sources(ioj-core-tests
  PRIVATE
    tests/display_name_tests.cpp
    tests/container_tests.cpp
    tests/constrained_value_tests.cpp
    tests/frame_array_tests.cpp
    tests/frame_memory_resource_tests.cpp
    tests/bump_resource_tests.cpp
    tests/countdown_tests.cpp
    tests/enum_array_tests.cpp
    tests/enum_range_tests.cpp
    tests/members_tests.cpp
    tests/loop_bounds_tests.cpp
    tests/projectile_intercept_tests.cpp
    tests/vector_math_tests.cpp
    tests/vector3d_tests.cpp
)

ioj_test(ioj-core-tests ioj-core)

target_link_libraries(ioj-core-tests
  PRIVATE
    ioj::test_pch
)

add_subdirectory(benchmarks)

add_library(structural-diff-reject-unsupported OBJECT EXCLUDE_FROM_ALL)
target_sources(structural-diff-reject-unsupported
  PRIVATE
    tests/structural_diff_reject_unsupported.cpp
)
target_link_libraries(structural-diff-reject-unsupported
  PRIVATE
    ioj-core-headers
    ioj_defaults
)
add_test(NAME StructuralDiffRejectsUnsupportedType
  COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
    -DREJECT_TARGET=structural-diff-reject-unsupported
    "-DEXPECTED_DIAGNOSTIC=Structural diff requires member names"
    -P "${PROJECT_SOURCE_DIR}/cmake/expect_compile_failure.cmake"
)
set_tests_properties(StructuralDiffRejectsUnsupportedType PROPERTIES
  LABELS "all;ioj;ioj-core;codegen;compile-contract;subprocess"
  RESOURCE_LOCK codegen-negative-build
)
