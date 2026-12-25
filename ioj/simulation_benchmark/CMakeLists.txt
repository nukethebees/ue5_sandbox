target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj
  PRIVATE
    src/benchmark_runner.cpp
    src/command_line.cpp
)
target_link_libraries(ioj
  PRIVATE
    CLI11::CLI11
    nlohmann_json::nlohmann_json
)
set_source_files_properties(src/benchmark_runner.cpp TARGET_DIRECTORY ioj PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
set_property(SOURCE src/benchmark_runner.cpp TARGET_DIRECTORY ioj PROPERTY COMPILE_DEFINITIONS
  IOJ_PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  IOJ_BENCHMARK_COMPILER_ID="${CMAKE_CXX_COMPILER_ID}"
  IOJ_BENCHMARK_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
)

add_subdirectory(tests)
