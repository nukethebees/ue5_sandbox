set(IOJ_S7_DEFINITIONS
  DISABLE_AUTOLOAD=1
  DISABLE_FILE_OUTPUT=1
  HAVE_COMPLEX_NUMBERS=0
  HAVE_COMPLEX_TRIG=0
  WITH_C_LOADER=0
  WITH_GMP=0
  WITH_MAIN=0
  WITH_SYSTEM_EXTRAS=0
)

add_library(sandbox-s7-third-party OBJECT)
set_target_properties(sandbox-s7-third-party PROPERTIES UNITY_BUILD OFF)
target_sources(sandbox-s7-third-party
  PRIVATE
    s7_sandbox.cpp
)
target_link_libraries(sandbox-s7-third-party
  PRIVATE
    ioj::cxx_standard
    ioj::asan
    ioj::cxx_conformance
    ioj::march
    "$<$<BOOL:${IOJ_WITH_UNREAL}>:ioj::release_optimization>"
)
target_compile_definitions(sandbox-s7-third-party
  PUBLIC
    ${IOJ_S7_DEFINITIONS}
)
target_include_directories(sandbox-s7-third-party SYSTEM
  PUBLIC
    s7
)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(sandbox-s7-third-party
    PRIVATE
      "-Wno-#pragma-messages"
      -Wno-constant-logical-operand
      -Wno-inconsistent-dllimport
  )
endif()
ioj_apply_abi(sandbox-s7-third-party)

target_include_directories(sandbox-s7-third-party
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
