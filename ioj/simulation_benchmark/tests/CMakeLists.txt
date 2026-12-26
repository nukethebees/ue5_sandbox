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
