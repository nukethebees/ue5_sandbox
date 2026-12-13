lispb_add_manifest_target(check-generated-native-soa-fixture check native-soa-fixture)

add_executable(native-soa-tests)
target_sources(native-soa-tests
  PRIVATE
    tests.cpp
    resolved_view_tests.cpp
    src/types.cpp
)
set_source_files_properties(resolved_view_tests.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
target_include_directories(native-soa-tests
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(native-soa-tests
  PRIVATE
    native-core-headers
    sandbox::native_defaults
)
ioj_native_test(native-soa-tests native-soa)
