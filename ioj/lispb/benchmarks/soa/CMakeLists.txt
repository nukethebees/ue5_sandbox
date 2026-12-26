add_executable(ioj-soa-benchmarks)
ioj_stage_runtime_dependencies(ioj-soa-benchmarks)
target_sources(ioj-soa-benchmarks
  PRIVATE
    production_benchmarks.cpp
    storage_benchmarks.cpp
)
set_target_properties(ioj-soa-benchmarks PROPERTIES UNITY_BUILD OFF)
ioj_enable_warnings(ioj-soa-benchmarks)
target_link_libraries(ioj-soa-benchmarks
  PRIVATE
    ioj
    benchmark::benchmark_main
    ioj::arch_avx2
    ioj::debug_symbols
    ioj::fp_precise
)
add_test(NAME ioj-soa-dry-run
  COMMAND ioj-soa-benchmarks --benchmark_dry_run
    "--benchmark_filter=^(Production|Storage)/"
    "--benchmark_out=${CMAKE_BINARY_DIR}/ioj-soa-dry-run.json"
    --benchmark_out_format=json
)
set_tests_properties(ioj-soa-dry-run PROPERTIES LABELS "ioj-soa")

add_custom_target(ioj-soa-production-report
  COMMAND "$<TARGET_FILE:ioj-soa-benchmarks>"
    "--benchmark_filter=Production/" --benchmark_repetitions=7
    --benchmark_enable_random_interleaving=true --benchmark_min_time=0.1s
    "--benchmark_out=${CMAKE_BINARY_DIR}/ioj-soa-production-results.json"
    --benchmark_out_format=json
  DEPENDS ioj-soa-benchmarks
  USES_TERMINAL
  VERBATIM
)
