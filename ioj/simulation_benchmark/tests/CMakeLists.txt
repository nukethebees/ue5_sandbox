add_executable(ioj-simulation-benchmark-tests)
target_sources(ioj-simulation-benchmark-tests PRIVATE simulation_benchmark_tests.cpp)
target_link_libraries(ioj-simulation-benchmark-tests
  PRIVATE
    ioj::level_scripts
    ioj::test_pch
)
target_compile_definitions(ioj-simulation-benchmark-tests
  PRIVATE
    ${project_source_definitions}
)

ioj_test(ioj-simulation-benchmark-tests ioj-simulation-benchmark)
