set(soa_fixture
  ${soa_output} --
  ${soa_output}/schema/soa-types.bee
  ${schema}/common-scalars.bee
  ${soa_output}/schema/ioj-soa-fixture.bee
)
set(soa_fixture ${soa_fixture} PARENT_SCOPE)
bee_add_target(generate-ioj-soa-fixture compile soa_fixture)
bee_add_target(check-generated-ioj-soa-fixture check soa_fixture)

set(core_sources "${PROJECT_SOURCE_DIR}/ioj/core/src")
add_executable(ioj-soa-tests)
bee_add_generation(soa_fixture)
bee_use_generation(ioj-soa-tests PRIVATE soa_fixture)
target_sources(ioj-soa-tests
  PRIVATE
    tests.cpp
    "${core_sources}/virtual_region.cpp"
    "${core_sources}/require.cpp"
)
ioj_add_generated_static_checks(ioj-soa-tests soa_fixture "${CMAKE_CURRENT_SOURCE_DIR}/include")
set_target_properties(ioj-soa-tests PROPERTIES UNITY_BUILD OFF)
target_include_directories(ioj-soa-tests
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(ioj-soa-tests
  PRIVATE
    ioj::core_headers
    ioj::defaults
    ioj::warnings
    GTest::gtest_main
    onecore
)
ioj_stage_runtime_dependencies(ioj-soa-tests)
add_test(NAME ioj-soa-tests COMMAND ioj-soa-tests)
set_tests_properties(ioj-soa-tests PROPERTIES LABELS "unit;all;ioj;ioj-soa")
add_dependencies(ioj-tests ioj-soa-tests)
