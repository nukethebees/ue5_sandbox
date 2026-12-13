add_executable(ioj-s7-tests)
target_sources(ioj-s7-tests
  PRIVATE
    interpreter_tests.cpp
)
target_include_directories(ioj-s7-tests
  PRIVATE
    ../runtime/src
)
target_include_directories(ioj-s7-tests SYSTEM
  PRIVATE
    ../third_party/s7
)

ioj_test(ioj-s7-tests ioj-s7)

add_executable(ioj-s7-ast-tests)
target_sources(ioj-s7-ast-tests
  PRIVATE
    ast_tests.cpp
    reader_tests.cpp
)
ioj_test(ioj-s7-ast-tests ioj-s7)
