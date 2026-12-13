add_executable(native-simulation-benchmark-tests)
ioj_stage_runtime_dependencies(native-simulation-benchmark-tests)
target_sources(native-simulation-benchmark-tests PRIVATE simulation_benchmark_tests.cpp)
target_link_libraries(native-simulation-benchmark-tests PRIVATE
  native-simulation-benchmark-lib
  sandbox::native_defaults
  ioj::test_pch
)
target_compile_definitions(native-simulation-benchmark-tests PRIVATE
  IOJ_PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

ioj_native_test(native-simulation-benchmark-tests native-simulation-benchmark)

add_test(NAME native-frame-memory-level-benchmark
  COMMAND "${IOJ_BENCHMARK_TOOLS}" frame-memory-level --seconds 20 --skip-build
)
set_tests_properties(native-frame-memory-level-benchmark PROPERTIES
  LABELS "frame-memory-level-benchmark"
  TIMEOUT 600
)
