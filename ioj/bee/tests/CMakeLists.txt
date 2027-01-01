set(CODEGEN_COMPILE_FIXTURE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/compile_fixture")
set(CODEGEN_COMPILE_FIXTURE_OUTPUT "${CODEGEN_COMPILE_FIXTURE_SOURCE}/generated")

set(fixture_schema ioj/bee/tests/compile_fixture)
set(compile_fixture
  ${fixture_output} --
  ${schema}/common-scalars.bee
  ${fixture_schema}/cpp-compile-fixture.bee
)
set(compile_fixture ${compile_fixture} PARENT_SCOPE)
bee_add_target(generate-codegen-compile-fixture compile compile_fixture)
bee_add_target(check-generated-codegen-compile-fixture check compile_fixture)

add_library(codegen-generated-compile-fixture INTERFACE)
bee_add_generation(compile_fixture)
bee_use_generation(codegen-generated-compile-fixture INTERFACE compile_fixture)
target_include_directories(codegen-generated-compile-fixture
  INTERFACE
    "${CODEGEN_COMPILE_FIXTURE_OUTPUT}"
)
target_link_libraries(codegen-generated-compile-fixture
  INTERFACE
    ioj::core_headers
    ioj::defaults
)

add_executable(bee-tests)
add_dependencies(bee-tests bee-executable)
target_sources(bee-tests
  PRIVATE
    generator_tests.cpp
    diagnostics_tests.cpp
    compiler_tests.cpp
    cpp_ir_tests.cpp
    validation_tests.cpp
)
target_compile_definitions(bee-tests
  PRIVATE
    ${project_source_definitions}
)
set_target_properties(bee-tests PROPERTIES UNITY_BUILD OFF)
target_link_libraries(bee-tests
  PRIVATE
    bee
    GTest::gtest_main
    ioj::test_pch
    ioj::codegen_pch
    ioj::warnings
    ioj::codegen_warnings
)

add_executable(bee-generated-cpp-tests)
ioj_stage_runtime_dependencies(bee-generated-cpp-tests)
target_sources(bee-generated-cpp-tests
  PRIVATE
    generated_tests.cpp
    packed_support_tests.cpp
    generated_enum_group_tests.cpp
    generated_reader_tests.cpp
)
ioj_add_generated_static_checks(bee-generated-cpp-tests compile_fixture "${CODEGEN_COMPILE_FIXTURE_OUTPUT}")
set_target_properties(bee-generated-cpp-tests PROPERTIES UNITY_BUILD OFF)
target_link_libraries(bee-generated-cpp-tests
  PRIVATE
    ioj
    codegen-generated-compile-fixture
    GTest::gtest_main
    ioj::test_pch
    ioj::warnings
    ioj::codegen_warnings
)

add_test(NAME bee-tests COMMAND bee-tests)
add_test(NAME bee-generated-cpp-tests COMMAND bee-generated-cpp-tests)
set_tests_properties(bee-tests bee-generated-cpp-tests PROPERTIES LABELS "unit;all;ioj;codegen")

add_test(NAME BeeSourceFormatter
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/source_formatter_tests.py"
    "$<TARGET_FILE:bee-executable>"
)
add_test(NAME BeeModules
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/module_cli_tests.py"
    "$<TARGET_FILE:bee-executable>"
)
set_tests_properties(BeeModules BeeSourceFormatter PROPERTIES LABELS "unit;ioj;codegen")

add_subdirectory(soa)
set(soa_fixture ${soa_fixture} PARENT_SCOPE)
