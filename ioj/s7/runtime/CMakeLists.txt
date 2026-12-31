target_include_directories(ioj-common
  INTERFACE
    include
)
set(runtime_exception_sources
  src/interpreter.cpp
  src/ast_materialization.cpp
  src/gc_protection.cpp
  src/sandbox_policy.cpp
  src/script_bindings.cpp
  src/platform/windows/script_files.cpp
)
target_sources(ioj-exceptions
  PRIVATE
    ${runtime_exception_sources}
)

ioj_link_private_libraries(sandbox-s7-third-party)
