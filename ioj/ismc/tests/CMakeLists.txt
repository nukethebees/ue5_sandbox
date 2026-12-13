add_executable(native-ismc-tests)
target_sources(native-ismc-tests
  PRIVATE
    transform_tests.cpp
    packing_tests.cpp
)
target_link_libraries(native-ismc-tests
  PRIVATE
    ioj::ismc
)
ioj_native_test(native-ismc-tests native-ismc)
