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

add_library(ioj_abi INTERFACE)
add_library(ioj::abi ALIAS ioj_abi)
if(WIN32)
  target_compile_definitions(ioj_abi INTERFACE _ITERATOR_DEBUG_LEVEL=0)
endif()

function(ioj_apply_abi target)
  set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
  target_link_libraries(${target} PUBLIC "$<BUILD_LOCAL_INTERFACE:ioj::abi>")
endfunction()

add_library(ioj_march INTERFACE)
add_library(ioj::march ALIAS ioj_march)
target_compile_definitions(ioj_march INTERFACE HWY_BASELINE_TARGETS=HWY_AVX2)
# Match Highway's HWY_TARGET_STR_AVX2, including its SSE4 prerequisites.
if(IOJ_IS_CLANG_CL)
  set(march_options /arch:AVX2 /clang:-maes /clang:-mpclmul)
else()
  set(march_options -mavx2 -maes -mpclmul -mbmi -mbmi2 -mfma -mf16c)
endif()
target_compile_options(ioj_march
  INTERFACE
    ${march_options}
)

add_library(ioj_release_optimization INTERFACE)
add_library(ioj::release_optimization ALIAS ioj_release_optimization)

if(IOJ_IS_CLANG_CL)
  set(release_flags /O2 /Ot /Ob3)
else()
  set(release_flags -O3)
endif()

set(genex_release "$<CONFIG:Release,RelWithDebInfo>")
set(release_optimization_options "$<${genex_release}:${release_flags}>")
target_compile_options(ioj_release_optimization
  INTERFACE
    "${release_optimization_options}"
)

add_library(ioj_fp_precise INTERFACE)
add_library(ioj::fp_precise ALIAS ioj_fp_precise)

set(fp_precise_options -ffp-contract=off)
if(IOJ_IS_CLANG_CL)
  list(PREPEND fp_precise_options -Xclang)
endif()
list(JOIN fp_precise_options " " fp_precise_group)
target_compile_options(ioj_fp_precise
  INTERFACE
    "SHELL:${fp_precise_group}"
)

add_library(ioj_debug_symbols INTERFACE)
add_library(ioj::debug_symbols ALIAS ioj_debug_symbols)

if(IOJ_IS_CLANG_CL)
  target_compile_options(ioj_debug_symbols INTERFACE /Zi)
  target_link_options(ioj_debug_symbols INTERFACE /DEBUG)
else()
  target_compile_options(ioj_debug_symbols INTERFACE -g)
  if(WIN32)
    target_compile_options(ioj_debug_symbols INTERFACE -gcodeview)
    target_link_options(ioj_debug_symbols INTERFACE -Xlinker /DEBUG)
  endif()
endif()
