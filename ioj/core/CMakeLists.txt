add_dependencies(ioj game-version)
set(core_sources
  src/fixed_tick.cpp
  "${IOJ_GAME_VERSION_DIR}/game_version.cpp"
  src/math_types_check.cpp
  src/rotator_math.cpp
  src/transform3f.cpp
  src/require.cpp
  src/rotator3d.cpp
  src/trigonometry.cpp
  src/virtual_region.cpp
  src/page_allocator.cpp
  src/chunk_resource.cpp
  src/scratch_memory.cpp
  src/projectile_intercept.cpp
)
set(core_exception_sources
  src/files.cpp
  src/paths.cpp
  src/display_name.cpp
  src/frame_memory_resource.cpp
  src/bump_resource.cpp
  src/structural_diff.cpp
)
target_sources(ioj
  PRIVATE
    ${core_sources}
)
target_sources(ioj-exceptions
  PRIVATE
    ${core_exception_sources}
)
target_link_libraries(ioj
  PRIVATE
    onecore
)

ioj_unreal_avx2_sources(
  ${core_sources}
  ${core_exception_sources}
)

set_source_files_properties(
  src/files.cpp
  src/frame_memory_resource.cpp
  src/bump_resource.cpp
  src/virtual_region.cpp
  src/require.cpp
  TARGET_DIRECTORY ioj
  PROPERTIES
    SKIP_UNITY_BUILD_INCLUSION ON
)

add_executable(ioj-core-tests)
target_sources(ioj-core-tests
  PRIVATE
    tests/constrained_value_tests.cpp
    tests/frame_array_tests.cpp
    tests/frame_memory_resource_tests.cpp
    tests/bump_resource_tests.cpp
    tests/virtual_region_tests.cpp
    tests/page_allocator_tests.cpp
    tests/chunk_resource_tests.cpp
    tests/scratch_memory_tests.cpp
    tests/virtual_array_tests.cpp
    tests/countdown_tests.cpp
    tests/enum_array_tests.cpp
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
