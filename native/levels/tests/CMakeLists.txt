add_executable(native-levels-tests)
ioj_stage_runtime_dependencies(native-levels-tests)

target_sources(native-levels-tests
  PRIVATE
    input_response_tests.cpp
    minefield_tests.cpp
    flight_input_tests.cpp
    session_tests.cpp
)
target_link_libraries(native-levels-tests
  PRIVATE
    native-levels
    native-test-support
    ioj::test_pch
)

ioj_native_test(native-levels-tests native-levels)
