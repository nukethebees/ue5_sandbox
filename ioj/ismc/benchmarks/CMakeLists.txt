add_executable(ioj-ismc-benchmarks)
ioj_stage_runtime_dependencies(ioj-ismc-benchmarks)
target_sources(ioj-ismc-benchmarks
  PRIVATE
    packing_benchmarks.cpp
)
target_link_libraries(ioj-ismc-benchmarks
  PRIVATE
    ioj
    benchmark::benchmark_main
)
ioj_enable_warnings(ioj-ismc-benchmarks)
include("${PROJECT_SOURCE_DIR}/cmake/benchmark_report.cmake")
ioj_add_benchmark_report(ioj-ismc-benchmark-report ioj-ismc-benchmarks
  "^ismc/[^/]+/(scalar|production)/"
  "${PROJECT_SOURCE_DIR}/.local/benchmarks/ismc/packing-results.json" 5 0.05s
  "Comparing scalar and production Highway packing"
)
