add_executable(ioj-simulation-benchmark-tests)
target_sources(ioj-simulation-benchmark-tests PRIVATE simulation_benchmark_tests.cpp)
target_link_libraries(ioj-simulation-benchmark-tests PRIVATE
  ioj::test_pch
)
target_compile_definitions(ioj-simulation-benchmark-tests PRIVATE
  IOJ_LEVEL_SCRIPTS="${PROJECT_SOURCE_DIR}/LevelScripts"
  IOJ_PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

ioj_test(ioj-simulation-benchmark-tests ioj-simulation-benchmark)

add_test(NAME ioj-frame-memory-level-benchmark
  COMMAND "${IOJ_BENCHMARK_TOOLS}" frame-memory-level --seconds 20 --skip-build
)
set_tests_properties(ioj-frame-memory-level-benchmark PROPERTIES
  LABELS "frame-memory-level-benchmark"
  TIMEOUT 600
)
