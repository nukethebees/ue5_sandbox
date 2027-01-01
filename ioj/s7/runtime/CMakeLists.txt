target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj
  PRIVATE
    src/interpreter.cpp
    src/ast_materialization.cpp
    src/gc_protection.cpp
    src/sandbox_policy.cpp
    src/script_bindings.cpp
    src/platform/windows/script_files.cpp
)

target_link_libraries(ioj PRIVATE sandbox-s7-third-party)
