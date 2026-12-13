add_executable(native-gfx-tests)
target_sources(native-gfx-tests
  PRIVATE
    space_dust_math_tests.cpp
)
target_link_libraries(native-gfx-tests
  PRIVATE
    ioj::gfx
)
ioj_native_test(native-gfx-tests native-gfx)
