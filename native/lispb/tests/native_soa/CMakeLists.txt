lispb_add_manifest_target(check-generated-native-soa-fixture check native-soa-fixture)

add_executable(native-soa-tests)
target_sources(native-soa-tests
  PRIVATE
    tests.cpp
    resolved_view_tests.cpp
    src/types.cpp
    include/native_soa/types.hpp
)
set_source_files_properties(resolved_view_tests.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
ioj_enable_warnings(native-soa-tests)
target_include_directories(native-soa-tests
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${PROJECT_SOURCE_DIR}/native/core/include"
)
target_link_libraries(native-soa-tests
  PRIVATE
    sandbox::native_defaults
    GTest::gtest_main
)
add_test(NAME native-soa-tests COMMAND native-soa-tests)
set_tests_properties(native-soa-tests PROPERTIES LABELS "unit;all;native;native-soa")
