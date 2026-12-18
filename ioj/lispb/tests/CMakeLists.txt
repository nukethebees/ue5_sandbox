set(CODEGEN_COMPILE_FIXTURE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/compile_fixture")
set(CODEGEN_COMPILE_FIXTURE_OUTPUT "${CODEGEN_COMPILE_FIXTURE_SOURCE}/generated")

set(fixture_schema ioj/lispb/tests/compile_fixture)
set(compile_fixture
  cpp-compile-fixture ${fixture_output} ${inventories} --
  ${fixture_schema}/fixture-types.lispb
  ${schema}/common-scalars.lispb
  ${fixture_schema}/signature-second.lispb
  ${fixture_schema}/cpp-compile-fixture.lispb
)
set(compile_fixture ${compile_fixture} PARENT_SCOPE)
lispb_add_target(generate-codegen-compile-fixture compile compile_fixture)
lispb_add_target(check-generated-codegen-compile-fixture check compile_fixture)

add_library(codegen-generated-compile-fixture OBJECT)
target_sources(codegen-generated-compile-fixture
  PRIVATE
    "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureFirst.cpp"
    "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureSecond.cpp"
    "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureDefinitions.cpp"
    "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SourceFacade.cpp"
    "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/PlainEnums.cpp"
)
set_target_properties(codegen-generated-compile-fixture PROPERTIES UNITY_BUILD OFF)
target_include_directories(codegen-generated-compile-fixture
  PUBLIC
    "${CODEGEN_COMPILE_FIXTURE_OUTPUT}"
    "${CODEGEN_COMPILE_FIXTURE_SOURCE}/include"
)
target_link_libraries(codegen-generated-compile-fixture
  PUBLIC
    ioj-core-headers
  PRIVATE
    ioj_defaults
)
ioj_enable_warnings(codegen-generated-compile-fixture CODEGEN)

add_executable(lispb-tests)
target_sources(lispb-tests
  PRIVATE
    syntax/reader_tests.cpp
    syntax/strings_tests.cpp
    ast_tests.cpp
    enum_group_tests.cpp
    environment_tests.cpp
    expr_tests.cpp
    generator_tests.cpp
    indexed_column_tests.cpp
    lowering_tests.cpp
    packed_value_tests.cpp
    diagnostics_tests.cpp
    compiler_tests.cpp
    record_lowering_tests.cpp
    schema_sources.cpp
    semantic_model_tests.cpp
    single_allocation_soa_tests.cpp
    source_loader_tests.cpp
    test_utilities.cpp
    validation_tests.cpp
)
set_target_properties(lispb-tests PROPERTIES UNITY_BUILD OFF)
target_link_libraries(lispb-tests
  PRIVATE
    lispb
    GTest::gtest_main
    ioj::test_pch
    ioj::codegen_pch
)
ioj_enable_warnings(lispb-tests CODEGEN)

add_executable(lispb-generated-cpp-tests)
ioj_stage_runtime_dependencies(lispb-generated-cpp-tests)
target_sources(lispb-generated-cpp-tests
  PRIVATE
    generated_tests.cpp
    packed_support_tests.cpp
    generated_enum_group_tests.cpp
    generated_reader_tests.cpp
    structural_diff_tests.cpp
)
set_target_properties(lispb-generated-cpp-tests PROPERTIES UNITY_BUILD OFF)
target_include_directories(lispb-generated-cpp-tests
  PRIVATE
    ../../core/tests/include
)
target_link_libraries(lispb-generated-cpp-tests
  PRIVATE
    ioj
    codegen-generated-compile-fixture
    GTest::gtest_main
    ioj::test_pch
)
ioj_enable_warnings(lispb-generated-cpp-tests CODEGEN)

add_test(NAME lispb-tests COMMAND lispb-tests)
add_test(NAME lispb-generated-cpp-tests COMMAND lispb-generated-cpp-tests)
set_tests_properties(lispb-tests lispb-generated-cpp-tests PROPERTIES LABELS "unit;all;ioj;codegen")

add_test(NAME LispBSourceFormatter
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/source_formatter_tests.py"
    "$<TARGET_FILE:lispb-executable>"
)
add_test(NAME LispBModules
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/module_cli_tests.py"
    "$<TARGET_FILE:lispb-executable>"
)
set_tests_properties(LispBModules LispBSourceFormatter PROPERTIES LABELS "unit;ioj;codegen")

add_subdirectory(soa)
set(soa_fixture ${soa_fixture} PARENT_SCOPE)
