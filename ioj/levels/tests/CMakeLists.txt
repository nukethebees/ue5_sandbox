add_executable(ioj-levels-tests)

target_sources(ioj-levels-tests
  PRIVATE
    input_response_tests.cpp
    minefield_tests.cpp
    flight_input_tests.cpp
    session_tests.cpp
    simulation_constraints_tests.cpp
)
target_link_libraries(ioj-levels-tests
  PRIVATE
    ioj::test_pch
)

ioj_test(ioj-levels-tests ioj-levels)
