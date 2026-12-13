add_library(sandbox-s7 STATIC)
target_sources(sandbox-s7
  PRIVATE
    src/interpreter.cpp
    src/ast_materialization.cpp
    src/s7_ownership.cpp
    src/sandbox_policy.cpp
    src/script_bindings.cpp
    src/platform/windows/file_handle.cpp
    src/platform/windows/utf_encoding.cpp
    src/platform/windows/canonical_path.cpp
    src/platform/windows/script_files.cpp
    src/script_loader.cpp
)
target_include_directories(sandbox-s7
  PUBLIC
    include
)

target_link_libraries(sandbox-s7
  PUBLIC
    sandbox::native_defaults
    native-s7-data
  PRIVATE
    sandbox-s7-third-party
    "$<$<BOOL:${IOJ_WITH_UNREAL}>:ioj::unreal_avx2>"
)
ioj_enable_warnings(sandbox-s7)

set_target_properties(sandbox-s7 PROPERTIES
  OUTPUT_NAME sandbox_s7
)
ioj_unreal_output(S7 sandbox-s7)
