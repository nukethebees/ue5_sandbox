add_executable(ioj-ismc-tests)
target_sources(ioj-ismc-tests
  PRIVATE
    transform_tests.cpp
    packing_tests.cpp
)
ioj_test(ioj-ismc-tests ioj-ismc)
