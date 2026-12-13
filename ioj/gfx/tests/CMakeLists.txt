add_executable(ioj-gfx-tests)
target_sources(ioj-gfx-tests
  PRIVATE
    space_dust_math_tests.cpp
)
ioj_test(ioj-gfx-tests ioj-gfx)
