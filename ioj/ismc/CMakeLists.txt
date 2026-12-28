target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj
  PRIVATE
    src/packing_highway.cpp
    src/packing_scalar.cpp
    src/transform_check.cpp
)
target_sources(ioj-exceptions
  PRIVATE
    src/transform_packer.cpp
)

set_source_files_properties(src/transform_packer.cpp src/packing_scalar.cpp
  TARGET_DIRECTORY ioj
  PROPERTIES
    SKIP_UNITY_BUILD_INCLUSION ON
    COMPILE_OPTIONS "${fp_precise_options}"
)

ioj_link_private_libraries(hwy)
set(highway_options -maes -mpclmul -mbmi2 -mfma -mf16c)
if(IOJ_IS_CLANG_CL)
  list(TRANSFORM highway_options PREPEND "/clang:")
endif()
set_source_files_properties(src/packing_highway.cpp
  TARGET_DIRECTORY ioj
  PROPERTIES
    SKIP_UNITY_BUILD_INCLUSION ON
    SKIP_PRECOMPILE_HEADERS ON
    COMPILE_DEFINITIONS HWY_COMPILE_ONLY_STATIC
    COMPILE_OPTIONS "${fp_precise_options};${highway_options}"
)

add_subdirectory(tests)
add_subdirectory(benchmarks)
