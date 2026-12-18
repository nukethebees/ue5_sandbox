set(soa_fixture
  ioj-soa-fixture ${soa_output} ${inventories} --
  ${soa_output}/schema/soa-types.lispb
  ${schema}/common-scalars.lispb
  ${soa_output}/schema/ioj-soa-fixture.lispb
)
set(soa_fixture ${soa_fixture} PARENT_SCOPE)
lispb_add_target(check-generated-ioj-soa-fixture check soa_fixture)

add_executable(ioj-soa-tests)
target_sources(ioj-soa-tests
  PRIVATE
    tests.cpp
    resolved_view_tests.cpp
    src/types.cpp
)
set_source_files_properties(resolved_view_tests.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
target_include_directories(ioj-soa-tests
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(ioj-soa-tests
  PRIVATE
    ioj-core-headers
    ioj_defaults
)
ioj_test(ioj-soa-tests ioj-soa)
