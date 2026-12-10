ioj_find_llvm_tool(IOJ_CLANG_FORMAT_EXECUTABLE clang-format)

add_library(lispb-compiler)
target_sources(lispb-compiler
  PRIVATE
    src/kernel/document.cpp
    src/kernel/expressions.cpp
    src/kernel/lowering.cpp
    src/kernel/module_lowering.cpp
    src/kernel/semantic_analysis.cpp
    src/kernel/reference_evaluator.cpp
    src/kernel/file_lowering.cpp
    src/kernel/test_renderer.cpp
    src/kernel/validation.cpp
    material/lib/src/CompiledMaterial.cpp
    material/lib/src/CustomInputs.cpp
    src/material_analysis.cpp
    material/lib/src/MaterialIR.cpp
    material/lib/src/NamedNodes.cpp
    material/lib/src/Nodes.cpp
    material/lib/src/Parameters.cpp
    material/lib/src/SourceHash.cpp
    material/lib/src/ValueType.cpp
    src/syntax/evaluator.cpp
    src/syntax/fields.cpp
    src/syntax/lexer.cpp
    src/syntax/macro_expansion.cpp
    src/syntax/parser.cpp
    src/syntax/reader.cpp
    src/syntax/source_error.cpp
    src/syntax/source_location.cpp
    src/syntax/sources.cpp
    src/syntax/syntax.cpp

    src/slate/document.cpp
    src/slate/semantic_analysis.cpp
    src/slate/lowering.cpp
    src/ast/cpp_declaration_id.cpp
    src/ast/cpp_files.cpp
    src/ast/cpp_ir.cpp
    src/ast/cpp_renderer.cpp
    src/ast/cpp_types.cpp
    src/ast/environment_guard.cpp
    src/ast/environments.cpp
    src/ast/include.cpp
    src/ast/modules.cpp
    src/ast/node_list_builder.cpp
    src/ast/render_context.cpp
    src/ast/render_state.cpp
    src/bit_layout.cpp
    src/child_occurrences.cpp
    src/compilation.cpp
    src/compiler.cpp
    src/complete_dependencies.cpp
    src/cpp_string.cpp
    src/declaration_schema.cpp
    src/declarations.cpp
    src/diagnostics.cpp
    src/enum_accessor_lowering.cpp
    src/enum_domains.cpp
    src/enum_lowering.cpp
    src/enum_ordering.cpp
    src/enum_schemas.cpp
    src/enum_storage_requirement.cpp
    src/enum_types.cpp
    src/enumerator_schemas.cpp
    src/external_types.cpp
    src/facade_lowering.cpp
    src/facade_method_schemas.cpp
    src/facade_schemas.cpp
    src/facade_types.cpp
    src/fixed_point_schemas.cpp
    src/fixed_point_types.cpp
    src/format_expansion.cpp
    src/format_generated.cpp
    src/function_schemas.cpp
    src/generator.cpp
    src/integer_domain.cpp
    src/integer_scalar_schemas.cpp
    src/integer_scalar_types.cpp
    src/integer_varint_schemas.cpp
    src/integer_varint_types.cpp
    src/linear_quantized_schemas.cpp
    src/linear_quantized_types.cpp
    src/lowering_context.cpp
    src/lowering_utils.cpp
    src/manifest.cpp
    src/material_compiler.cpp
    src/mini_float_schemas.cpp
    src/mini_float_types.cpp
    src/module_assembly.cpp
    src/module_settings_store.cpp
    src/normal_module_schemas.cpp
    src/optional_presence_bit_schemas.cpp
    src/optional_presence_bit_types.cpp
    src/optional_sentinel_schemas.cpp
    src/optional_sentinel_types.cpp
    src/output.cpp
    src/packed_integer_value.cpp
    src/packed_named_code_schemas.cpp
    src/packed_value_internal.cpp
    src/packed_value_lowering.cpp
    src/parameter_schemas.cpp
    src/physical_type_use.cpp
    src/project.cpp
    src/project_loader.cpp
    src/project_parser.cpp
    src/record_fields.cpp
    src/record_group_lowering.cpp
    src/record_lowering.cpp
    src/record_reader_lowering.cpp
    src/record_schemas.cpp
    src/record_types.cpp
    src/registered_types.cpp
    src/resolved_children.cpp
    src/resolved_occurrences.cpp
    src/rooted_path.cpp
    src/schema.cpp
    src/schema_parser.cpp
    src/semantic_relation_schemas.cpp
    src/setting_category_schemas.cpp
    src/setting_control_schemas.cpp
    src/setting_schemas.cpp
    src/settings_lowering.cpp
    src/settings_module_schemas.cpp
    src/single_allocation_soa_emission.cpp
    src/single_allocation_soa_lowering.cpp
    src/single_allocation_soa_model.cpp
    src/soa_api.cpp
    src/soa_body.cpp
    src/soa_columns.cpp
    src/soa_lowering.cpp
    src/soa_mask_dimension_schemas.cpp
    src/soa_member_schemas.cpp
    src/soa_schemas.cpp
    src/soa_types.cpp
    src/source_loader.cpp
    src/string_enum_parser.cpp
    src/type_graph.cpp
    src/type_reference_role.cpp
    src/type_refs.cpp
    src/type_registry.cpp
    src/umbrella_module_schemas.cpp
    src/union_lowering.cpp
    src/union_schemas.cpp
    src/union_types.cpp
    src/validation.cpp
)
if(WIN32)
  target_sources(lispb-compiler PRIVATE src/platform/windows/output_path_key.cpp)
else()
  target_sources(lispb-compiler PRIVATE src/platform/posix/output_path_key.cpp)
endif()

set_source_files_properties(
  src/syntax/evaluator.cpp
  src/syntax/fields.cpp
  src/syntax/parser.cpp
  src/syntax/lexer.cpp
  src/syntax/macro_expansion.cpp
  src/syntax/reader.cpp

  src/diagnostics.cpp
  PROPERTIES UNITY_GROUP syntax
)
set_source_files_properties(
  src/syntax/syntax.cpp
  src/syntax/sources.cpp
  src/syntax/source_location.cpp
  src/syntax/source_error.cpp
  PROPERTIES UNITY_GROUP sources
)
set_source_files_properties(
  src/material_analysis.cpp
  material/lib/src/MaterialIR.cpp
  material/lib/src/CustomInputs.cpp
  material/lib/src/Nodes.cpp
  material/lib/src/Parameters.cpp
  material/lib/src/NamedNodes.cpp
  material/lib/src/ValueType.cpp
  material/lib/src/SourceHash.cpp
  PROPERTIES UNITY_GROUP material
)
set_source_files_properties(
  src/slate/document.cpp
  src/slate/semantic_analysis.cpp
  src/slate/lowering.cpp
  PROPERTIES UNITY_GROUP slate
)
set_source_files_properties(
  src/project.cpp
  src/project_loader.cpp
  src/project_parser.cpp
  src/rooted_path.cpp
  PROPERTIES UNITY_GROUP project
)
set_source_files_properties(
  src/compiler.cpp
  src/material_compiler.cpp
  PROPERTIES UNITY_GROUP driver
)
set_source_files_properties(
  src/output.cpp
  src/compilation.cpp
  src/format_generated.cpp
  PROPERTIES UNITY_GROUP publication
)
set_target_properties(lispb-compiler PROPERTIES UNITY_BUILD_MODE GROUP)
target_compile_definitions(lispb-compiler
  PRIVATE
    IOJ_CLANG_FORMAT_EXECUTABLE="${IOJ_CLANG_FORMAT_EXECUTABLE}"
)
target_include_directories(lispb-compiler
  PUBLIC
    include
    material/lib/include
)
target_link_libraries(lispb-compiler
  PUBLIC
    sandbox::native_defaults
    native-core-headers
  PRIVATE
    lispb-strings
    ioj::codegen_pch
)
ioj_enable_warnings(lispb-compiler CODEGEN)

add_library(lispb-strings OBJECT)
target_sources(lispb-strings
  PRIVATE
    src/strings.cpp
)
target_include_directories(lispb-strings
  PUBLIC
    include
)
target_link_libraries(lispb-strings
  PUBLIC
    sandbox::native_defaults
)
ioj_enable_warnings(lispb-strings CODEGEN)
ioj_apply_native_abi(lispb-strings)

add_library(lispb-form-output OBJECT)
target_sources(lispb-form-output
  PRIVATE
    src/output/form_builder.cpp
    src/output/sexpr_ir.cpp
    src/output/sexpr_renderer.cpp
)
target_include_directories(lispb-form-output
  PUBLIC
    include
)
target_link_libraries(lispb-form-output
  PUBLIC
    sandbox::native_defaults
  PRIVATE
    ioj::codegen_pch
)
ioj_enable_warnings(lispb-form-output CODEGEN)
ioj_apply_native_abi(lispb-form-output)

add_executable(lispb-syntax-tests)
target_sources(lispb-syntax-tests
  PRIVATE
    tests/syntax/reader_tests.cpp
    tests/syntax/strings_tests.cpp
)
target_link_libraries(lispb-syntax-tests PRIVATE
  lispb-compiler
  GTest::gtest_main
  sandbox::native_defaults
  ioj::test_pch
  ioj::codegen_pch
)
ioj_enable_warnings(lispb-syntax-tests CODEGEN)
add_test(NAME LispbSyntaxTests COMMAND lispb-syntax-tests)
set_tests_properties(LispbSyntaxTests PROPERTIES LABELS "unit;all;native;codegen")
add_subdirectory(material)

if(IOJ_LISPB_HOST_BUILD)
  add_executable(lispb-executable)
  target_sources(lispb-executable
    PRIVATE
      src/main.cpp
      src/source_formatter.cpp
  )
  target_link_libraries(lispb-executable
    PRIVATE
      lispb-compiler
      sandbox::native_defaults
  )
  set_target_properties(lispb-executable PROPERTIES
    OUTPUT_NAME lispb
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<0:>"
  )
  ioj_enable_warnings(lispb-executable CODEGEN)
else()
  include("${PROJECT_SOURCE_DIR}/cmake/lispb_host_tool.cmake")
endif()
add_custom_target(lispb DEPENDS lispb-executable)

set(CODEGEN_COMPILE_FIXTURE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/tests/compile_fixture")
set(CODEGEN_COMPILE_FIXTURE_OUTPUT "${CODEGEN_COMPILE_FIXTURE_SOURCE}/generated")
set(CODEGEN_COMPILE_FIXTURE_HEADERS
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/Records.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/NestedSettings.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/NestedSettings_reader.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/FieldMasks.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/RestrictionRows.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/ReferenceFacade.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/Generated.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/Mixed.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureFirst.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureSecond.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureDefinitions.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/InlineFacade.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SourceFacade.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/PlainEnums.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/GroupedEnums.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/PackedEnums.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/ScalarValues.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/PackedValues.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/UnifiedPacked.h"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/PackedLookup.h"
)
set(CODEGEN_COMPILE_FIXTURE_SOURCES
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureFirst.cpp"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureSecond.cpp"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SignatureDefinitions.cpp"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/SourceFacade.cpp"
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}/PlainEnums.cpp"
)

function(lispb_add_manifest_target target operation)
  set(commands)
  foreach(entry IN LISTS ARGN)
    list(APPEND commands COMMAND "$<TARGET_FILE:lispb-executable>" "${PROJECT_SOURCE_DIR}/lispb/project.lispb"
      --${operation} ${entry} --build-root "${CMAKE_BINARY_DIR}")
  endforeach()
  add_custom_target(${target}
    ${commands}
    DEPENDS lispb-executable
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
  )
endfunction()

lispb_add_manifest_target(generate-codegen-compile-fixture compile cpp-compile-fixture)
lispb_add_manifest_target(check-generated-codegen-compile-fixture check cpp-compile-fixture)

add_library(codegen-generated-compile-fixture OBJECT)
target_sources(codegen-generated-compile-fixture PRIVATE
  ${CODEGEN_COMPILE_FIXTURE_HEADERS}
  ${CODEGEN_COMPILE_FIXTURE_SOURCES}
)
set_target_properties(codegen-generated-compile-fixture PROPERTIES UNITY_BUILD OFF)
target_include_directories(codegen-generated-compile-fixture PUBLIC
  "${CODEGEN_COMPILE_FIXTURE_OUTPUT}"
  "${CODEGEN_COMPILE_FIXTURE_SOURCE}/include"
  "${PROJECT_SOURCE_DIR}/native/core/include"
)
target_link_libraries(codegen-generated-compile-fixture PRIVATE sandbox::native_defaults)
ioj_enable_warnings(codegen-generated-compile-fixture CODEGEN)

# The CLI normally builds in the separate host tree. The assembly probes have no build target.
if(IOJ_ENABLE_CLANG_TIDY)
  add_library(lispb-tidy-sources OBJECT EXCLUDE_FROM_ALL)
  target_sources(lispb-tidy-sources
    PRIVATE
      src/main.cpp
      tests/entity_id_performance_probes.cpp
      tests/packed_performance_probes.cpp
  )
  target_link_libraries(lispb-tidy-sources
    PRIVATE
      lispb-compiler
      codegen-generated-compile-fixture
      native-simulation
      sandbox::native_defaults
  )
endif()

add_executable(codegen-generated-tests)
target_sources(codegen-generated-tests PRIVATE
  tests/generated_tests.cpp
  tests/packed_support_tests.cpp
  tests/generated_enum_group_tests.cpp
  tests/generated_reader_tests.cpp
  tests/structural_diff_tests.cpp
  tests/enum_formatter_tests.cpp
)
set_target_properties(codegen-generated-tests PROPERTIES UNITY_BUILD OFF)
target_link_libraries(codegen-generated-tests
  PRIVATE
    native-test-support
    codegen-generated-compile-fixture
    sandbox-s7
    GTest::gtest_main
    sandbox::native_defaults
    ioj::test_pch
)
ioj_enable_warnings(codegen-generated-tests CODEGEN)

add_executable(codegen-tests
  tests/enum_group_tests.cpp
  tests/test_utilities.cpp
  tests/ast_tests.cpp
  tests/environment_tests.cpp
  tests/expr_tests.cpp
  tests/single_allocation_soa_tests.cpp
  tests/generator_tests.cpp
  tests/source_loader_tests.cpp
  tests/lowering_tests.cpp
  tests/packed_value_tests.cpp
  tests/project_tests.cpp
  tests/record_lowering_tests.cpp
  tests/union_lowering_tests.cpp
  tests/semantic_model_tests.cpp
  tests/validation_tests.cpp
)
set_target_properties(codegen-tests PROPERTIES UNITY_BUILD OFF)
target_sources(codegen-tests
  PRIVATE
    tests/indexed_column_tests.cpp
)
add_dependencies(codegen-tests
  codegen-generated-tests
  lispb-syntax-tests
  material-gen-tests
)
target_link_libraries(codegen-tests PRIVATE
  lispb-compiler
  GTest::gtest_main
  sandbox::native_defaults
  ioj::test_pch
  ioj::codegen_pch
)
ioj_enable_warnings(codegen-tests CODEGEN)
target_compile_definitions(codegen-tests PRIVATE
  IOJ_CODEGEN_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(NAME codegen-tests COMMAND codegen-tests)
add_test(NAME LispBSourceFormatter
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/source_formatter_tests.py"
    "$<TARGET_FILE:lispb-executable>"
)
add_test(NAME LispBModules
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/module_cli_tests.py"
    "$<TARGET_FILE:lispb-executable>"
)
set_tests_properties(LispBModules LispBSourceFormatter PROPERTIES LABELS "unit;native;codegen")
set_tests_properties(codegen-tests PROPERTIES LABELS "unit;all;native;codegen")
add_test(NAME codegen-generated-tests COMMAND codegen-generated-tests)
set_tests_properties(codegen-generated-tests PROPERTIES LABELS "unit;all;native;codegen")
add_library(codegen-reject-unsupported-reader OBJECT EXCLUDE_FROM_ALL)
target_sources(codegen-reject-unsupported-reader
  PRIVATE
    tests/compile_fixture/unsupported_reader.cpp
)
target_link_libraries(codegen-reject-unsupported-reader
  PRIVATE
    codegen-generated-compile-fixture
    native-s7-data
    sandbox::native_defaults
)
ioj_enable_warnings(codegen-reject-unsupported-reader CODEGEN)
add_test(NAME S7ReaderRejectsUnsupportedMember
  COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
    -DREJECT_TARGET=codegen-reject-unsupported-reader
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/reject_unsupported_reader.cmake"
)
set_tests_properties(S7ReaderRejectsUnsupportedMember PROPERTIES
  LABELS "all;native;codegen;compile-contract;subprocess"
  RESOURCE_LOCK codegen-negative-build
)
foreach(contract IN ITEMS short wrong_type scalar)
  set(reject_target "codegen-reject-packed-array-${contract}")
  add_library(${reject_target} OBJECT EXCLUDE_FROM_ALL)
  target_sources(${reject_target} PRIVATE tests/compile_fixture/rejected_array_${contract}.cpp)
  target_link_libraries(${reject_target}
    PRIVATE
      codegen-generated-compile-fixture
      sandbox::native_defaults
      native-core
  )
  add_test(NAME EnumAccessorRejectsArray_${contract}
    COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
      "-DREJECT_TARGET=${reject_target}" "-DEXPECTED_DIAGNOSTIC=std::array<bool, *2>"
      -P "${PROJECT_SOURCE_DIR}/cmake/expect_compile_failure.cmake"
  )
  set_tests_properties(EnumAccessorRejectsArray_${contract} PROPERTIES
    LABELS "all;native;codegen;compile-contract"
    RESOURCE_LOCK codegen-negative-build
  )
endforeach()

add_library(codegen-reject-unmapped-key OBJECT EXCLUDE_FROM_ALL tests/compile_fixture/unsupported_enum_accessor.cpp)
target_link_libraries(codegen-reject-unmapped-key PRIVATE codegen-generated-compile-fixture sandbox::native_defaults native-core)
add_test(NAME EnumAccessorRejectsUnmappedKey
  COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
    -DREJECT_TARGET=codegen-reject-unmapped-key "-DEXPECTED_DIAGNOSTIC=Unsupported enum accessor key"
    -P "${PROJECT_SOURCE_DIR}/cmake/expect_compile_failure.cmake"
)
set_tests_properties(EnumAccessorRejectsUnmappedKey PROPERTIES
  LABELS "all;native;codegen;compile-contract;subprocess" RESOURCE_LOCK codegen-negative-build)
add_library(codegen-reject-single-DEFAULT OBJECT EXCLUDE_FROM_ALL)
target_sources(codegen-reject-single-DEFAULT PRIVATE tests/compile_fixture/rejected_leaf.cpp)
add_dependencies(codegen-reject-single-DEFAULT codegen-generated-compile-fixture)
target_compile_definitions(codegen-reject-single-DEFAULT PRIVATE CODEGEN_BAD_DEFAULT)
target_include_directories(codegen-reject-single-DEFAULT
  PRIVATE
    "${CODEGEN_COMPILE_FIXTURE_OUTPUT}"
    "${CODEGEN_COMPILE_FIXTURE_SOURCE}/include"
    "${PROJECT_SOURCE_DIR}/native/core/include"
)
target_link_libraries(codegen-reject-single-DEFAULT PRIVATE sandbox::native_defaults)
ioj_enable_warnings(codegen-reject-single-DEFAULT CODEGEN)
add_test(NAME SingleAllocationRejectsDEFAULT
  COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
    -DREJECT_TARGET=codegen-reject-single-DEFAULT "-DEXPECTED_DIAGNOSTIC=Single-allocation leaf requires"
    -P "${PROJECT_SOURCE_DIR}/cmake/expect_compile_failure.cmake"
)
set_tests_properties(SingleAllocationRejectsDEFAULT PROPERTIES
  LABELS "all;native;codegen;compile-contract;subprocess" RESOURCE_LOCK codegen-negative-build)
add_test(NAME CodegenCliRejectsInvalidArguments
  COMMAND "${CMAKE_COMMAND}"
    "-DEXECUTABLE=$<TARGET_FILE:lispb-executable>"
    "-DPROJECT_FILE=${PROJECT_SOURCE_DIR}/lispb/project.lispb"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/reject_cli_arguments.cmake"
)
set_tests_properties(CodegenCliRejectsInvalidArguments PROPERTIES
  LABELS "unit;all;native;codegen"
)

lispb_add_manifest_target(generate-code compile
  compiler-ir compiler-schema project-schema slate-schema kernel-schema material-schema sandbox-code cpp-compile-fixture native-soa-fixture
)
lispb_add_manifest_target(check-generated-code check
  compiler-ir compiler-schema project-schema slate-schema kernel-schema material-schema sandbox-code cpp-compile-fixture native-soa-fixture
)

add_subdirectory(slate)
add_subdirectory(kernel)
add_subdirectory(tests/native_soa)
add_subdirectory(benchmarks/soa)
