target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj
  PRIVATE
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
    COMPILE_OPTIONS "$<$<BOOL:${IOJ_IS_CLANG_CL}>:-Xclang>;-ffp-contract=off"
)
ioj_link_private_libraries(hwy)
target_link_libraries(ioj
  PRIVATE
    ioj-ismc-highway-avx2
)

# Isolate AVX2 from the scalar reference and preserve packing arithmetic.
add_library(ioj-ismc-highway-avx2 OBJECT)
set_target_properties(ioj-ismc-highway-avx2 PROPERTIES UNITY_BUILD OFF)
target_sources(ioj-ismc-highway-avx2 PRIVATE src/packing_highway.cpp)
target_include_directories(ioj-ismc-highway-avx2 PRIVATE include)
target_compile_definitions(ioj-ismc-highway-avx2 PRIVATE HWY_COMPILE_ONLY_STATIC)
target_link_libraries(ioj-ismc-highway-avx2
  PRIVATE
    ioj-core-headers
    hwy
    ioj_defaults
    ioj::fp_precise
    ioj::march
)
if(IOJ_IS_CLANG_CL)
  target_compile_options(ioj-ismc-highway-avx2
    PRIVATE
      /clang:-maes /clang:-mpclmul /clang:-mbmi2 /clang:-mfma /clang:-mf16c
  )
else()
  target_compile_options(ioj-ismc-highway-avx2
    PRIVATE
      -maes -mpclmul -mbmi2 -mfma -mf16c
  )
endif()
ioj_apply_abi(ioj-ismc-highway-avx2)
ioj_enable_warnings(ioj-ismc-highway-avx2)

add_subdirectory(tests)
add_subdirectory(benchmarks)
