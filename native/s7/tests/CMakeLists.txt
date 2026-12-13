add_executable(sandbox-s7-tests)
target_sources(sandbox-s7-tests
  PRIVATE
    interpreter_tests.cpp
)
target_include_directories(sandbox-s7-tests
  PRIVATE
    ../runtime/lib/src
)
target_include_directories(sandbox-s7-tests SYSTEM
  PRIVATE
    ../third_party/s7
)
target_link_libraries(sandbox-s7-tests
  PRIVATE
    sandbox-s7
    sandbox::native_defaults
)

ioj_native_test(sandbox-s7-tests native-s7)

add_executable(native-s7-ast-tests)
target_sources(native-s7-ast-tests
  PRIVATE
    ast_tests.cpp
    reader_tests.cpp
)
target_link_libraries(native-s7-ast-tests
  PRIVATE
    sandbox-s7
    native-test-support
)
ioj_native_test(native-s7-ast-tests native-s7)
