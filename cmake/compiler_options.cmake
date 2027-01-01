add_library(ioj_cxx INTERFACE)
add_library(ioj::cxx ALIAS ioj_cxx)
target_compile_features(ioj_cxx
  INTERFACE
    cxx_std_26
)
if(IOJ_IS_CLANG_CL)
  target_compile_options(ioj_cxx
    INTERFACE
      "$<${genex_cxx}:/permissive->"
  )
endif()

add_library(ioj_march INTERFACE)
add_library(ioj::march ALIAS ioj_march)
target_compile_definitions(ioj_march INTERFACE HWY_BASELINE_TARGETS=HWY_AVX2)
# Match Highway's HWY_TARGET_STR_AVX2, including its SSE4 prerequisites.
if(IOJ_IS_CLANG_CL)
  set(march_options /arch:AVX2)
elseif(IOJ_IS_CLANG_GNU)
  set(march_options -mavx2 -mbmi -mbmi2 -mfma -mf16c)
endif()
if(IOJ_IS_CLANG)
  target_compile_options(ioj_march
    INTERFACE
      ${march_options}
      -maes
      -mpclmul
  )
endif()

add_library(ioj_fp_precise INTERFACE)
add_library(ioj::fp_precise ALIAS ioj_fp_precise)
if(IOJ_IS_CLANG)
  target_compile_options(ioj_fp_precise
    INTERFACE
      -Xclang=-ffp-contract=off
  )
endif()

add_library(ioj_debug_symbols INTERFACE)
add_library(ioj::debug_symbols ALIAS ioj_debug_symbols)
if(IOJ_IS_CLANG)
  target_compile_options(ioj_debug_symbols
    INTERFACE
      -g
  )
endif()
if(WIN32)
  target_link_options(ioj_debug_symbols
    INTERFACE
      LINKER:/DEBUG
  )
endif()
