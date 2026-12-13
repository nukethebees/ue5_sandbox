ioj_find_llvm_tool(SBX_LLVM_NM llvm-nm)
ioj_find_llvm_tool(SBX_LLVM_READOBJ llvm-readobj)

set(SBX_MIMALLOC_ROOT "${PROJECT_SOURCE_DIR}/ioj/third_party/mimalloc")
set(SBX_MIMALLOC_SOURCE "${SBX_MIMALLOC_ROOT}/src/static.c")
set(SBX_MIMALLOC_PREFIX_HEADER
  "${CMAKE_CURRENT_BINARY_DIR}/generated/sbx_mimalloc_prefix.h"
)
sandbox_add_rust_host_tool(
  ioj-binary-tools
  IOJ_BINARY_TOOLS
)

set_source_files_properties("${SBX_MIMALLOC_SOURCE}" PROPERTIES LANGUAGE CXX)

function(configure_sbx_mimalloc_object target)
  target_link_libraries(${target}
    PRIVATE
      ioj::cxx_standard ioj::asan
  )
  target_include_directories(${target}
    PRIVATE
      "${SBX_MIMALLOC_ROOT}/include"
  )
  target_compile_definitions(${target}
    PRIVATE
      MI_BUILD_RELEASE=1
      MI_DEBUG=0
      MI_STATIC_LIB=1
      MI_WIN_NOREDIRECT=1
  )
  ioj_apply_abi(${target})
  set_property(TARGET ${target} PROPERTY POSITION_INDEPENDENT_CODE ON)
endfunction()

add_library(ioj-mimalloc-prefix-probe OBJECT "${SBX_MIMALLOC_SOURCE}")
set_target_properties(ioj-mimalloc-prefix-probe PROPERTIES UNITY_BUILD OFF)
configure_sbx_mimalloc_object(ioj-mimalloc-prefix-probe)

add_custom_command(
  OUTPUT "${SBX_MIMALLOC_PREFIX_HEADER}"
  COMMAND "${IOJ_BINARY_TOOLS}" mimalloc-symbols generate
    --nm "${SBX_LLVM_NM}"
    --readobj "${SBX_LLVM_READOBJ}"
    --output "${SBX_MIMALLOC_PREFIX_HEADER}"
    $<TARGET_OBJECTS:ioj-mimalloc-prefix-probe>
  DEPENDS $<TARGET_OBJECTS:ioj-mimalloc-prefix-probe> "${IOJ_BINARY_TOOLS}" ioj-binary-tools-host
  COMMAND_EXPAND_LISTS
  VERBATIM
)
add_custom_target(ioj-mimalloc-prefix-header DEPENDS "${SBX_MIMALLOC_PREFIX_HEADER}")

add_library(ioj-mimalloc-implementation OBJECT "${SBX_MIMALLOC_SOURCE}")
set_target_properties(ioj-mimalloc-implementation PROPERTIES UNITY_BUILD OFF)
configure_sbx_mimalloc_object(ioj-mimalloc-implementation)
target_compile_definitions(ioj-mimalloc-implementation
  PRIVATE
    SBX_MIMALLOC_PREFIXED_LINKER_INCLUDES=1
)
add_dependencies(ioj-mimalloc-implementation ioj-mimalloc-prefix-header)
if(IOJ_IS_CLANG_CL)
  target_compile_options(ioj-mimalloc-implementation
    PRIVATE
      /Zl
      "/FI${SBX_MIMALLOC_PREFIX_HEADER}"
  )
else()
  target_compile_options(ioj-mimalloc-implementation
    PRIVATE
      -fno-autolink
      -include "${SBX_MIMALLOC_PREFIX_HEADER}"
  )
endif()

set(SBX_MIMALLOC_AUDIT_STAMP "${CMAKE_CURRENT_BINARY_DIR}/ioj-mimalloc-symbol-audit.stamp")
add_custom_command(
  OUTPUT "${SBX_MIMALLOC_AUDIT_STAMP}"
  COMMAND "${IOJ_BINARY_TOOLS}" mimalloc-symbols verify
    --nm "${SBX_LLVM_NM}"
    --readobj "${SBX_LLVM_READOBJ}"
    $<TARGET_OBJECTS:ioj-mimalloc-implementation>
  COMMAND "${CMAKE_COMMAND}" -E touch "${SBX_MIMALLOC_AUDIT_STAMP}"
  DEPENDS $<TARGET_OBJECTS:ioj-mimalloc-implementation> "${IOJ_BINARY_TOOLS}"
    ioj-mimalloc-implementation ioj-binary-tools-host
  COMMAND_EXPAND_LISTS
  VERBATIM
)
add_custom_target(ioj-mimalloc-symbol-audit DEPENDS "${SBX_MIMALLOC_AUDIT_STAMP}")

add_library(ioj-mimalloc SHARED)
set_target_properties(ioj-mimalloc PROPERTIES UNITY_BUILD OFF)
target_sources(ioj-mimalloc
  PRIVATE
    src/memory_resource.cpp
    $<TARGET_OBJECTS:ioj-mimalloc-implementation>
)
target_include_directories(ioj-mimalloc
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_include_directories(ioj-mimalloc SYSTEM
  PRIVATE
    "${SBX_MIMALLOC_ROOT}/include"
)
target_link_libraries(ioj-mimalloc
  PRIVATE
    ioj_defaults
    psapi shell32 user32 advapi32 bcrypt
)
target_compile_definitions(ioj-mimalloc PRIVATE IOJ_MIMALLOC_EXPORTS)
if(IOJ_WITH_TRACY)
  target_compile_definitions(ioj-mimalloc PRIVATE IOJ_WITH_TRACY)
  target_include_directories(ioj-mimalloc PRIVATE ../profiling/include)
  target_link_libraries(ioj-mimalloc PRIVATE Tracy::TracyClient)
endif()
ioj_apply_abi(ioj-mimalloc)
ioj_enable_warnings(ioj-mimalloc)
add_dependencies(ioj-mimalloc ioj-mimalloc-symbol-audit)

if(IOJ_WITH_UNREAL)
  target_link_libraries(ioj-mimalloc-prefix-probe
    PRIVATE
      ioj::unreal_avx2
  )
  target_link_libraries(ioj-mimalloc-implementation
    PRIVATE
      ioj::unreal_avx2
  )
  target_link_libraries(ioj-mimalloc
    PRIVATE
      ioj::unreal_avx2
  )
endif()

add_executable(ioj-mimalloc-tests tests/memory_tests.cpp)
ioj_stage_runtime_dependencies(ioj-mimalloc-tests)
target_link_libraries(ioj-mimalloc-tests
  PRIVATE
    ioj-mimalloc
    ioj_defaults
)
ioj_enable_warnings(ioj-mimalloc-tests)
ioj_apply_abi(ioj-mimalloc-tests)

add_test(NAME ioj-mimalloc-tests COMMAND ioj-mimalloc-tests)
set_tests_properties(ioj-mimalloc-tests PROPERTIES LABELS "unit;all;ioj;ioj-mimalloc")
