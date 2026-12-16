ioj_find_llvm_tool(IOJ_CLANG_FORMAT_EXECUTABLE clang-format)

add_library(lispb STATIC)
target_sources(lispb
  PRIVATE
    src/strings.cpp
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
    src/complete_dependencies.cpp
    src/cpp_string.cpp
    src/declaration_schema.cpp
    src/declarations.cpp
    src/enum_accessor_lowering.cpp
    src/enum_domains.cpp
    src/enum_array_lowering.cpp
    src/enum_array_schemas.cpp
    src/enum_array_types.cpp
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
    src/format_expansion.cpp
    src/function_schemas.cpp
    src/generator.cpp
    src/integer_domain.cpp
    src/integer_scalar_schemas.cpp
    src/integer_scalar_types.cpp
    src/lowering_context.cpp
    src/lowering_utils.cpp
    src/manifest.cpp
    src/module_assembly.cpp
    src/module_settings_store.cpp
    src/normal_module_schemas.cpp
    src/packed_integer_value.cpp
    src/packed_named_code_schemas.cpp
    src/packed_value_internal.cpp
    src/packed_value_lowering.cpp
    src/parameter_schemas.cpp
    src/physical_type_use.cpp
    src/record_fields.cpp
    src/record_group_lowering.cpp
    src/record_lowering.cpp
    src/record_reader_lowering.cpp
    src/record_schemas.cpp
    src/record_types.cpp
    src/registered_types.cpp
    src/resolved_children.cpp
    src/resolved_occurrences.cpp
    src/schema.cpp
    src/schema_analysis.cpp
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
    src/source_formatter.cpp
    src/string_enum_parser.cpp
    src/tagged_union_schemas.cpp
    src/tagged_union_types.cpp
    src/type_graph.cpp
    src/type_reference_role.cpp
    src/type_refs.cpp
    src/type_registry.cpp
    src/validation.cpp
)
if(WIN32)
  target_sources(lispb PRIVATE src/platform/windows/output_path_key.cpp)
else()
  target_sources(lispb PRIVATE src/platform/posix/output_path_key.cpp)
endif()

function(lispb_unity_group group)
  target_sources(lispb
    PRIVATE
      ${ARGN}
  )
  set_source_files_properties(${ARGN} PROPERTIES UNITY_GROUP ${group})
endfunction()

lispb_unity_group(syntax
  src/syntax/evaluator.cpp
  src/syntax/fields.cpp
  src/syntax/lexer.cpp
  src/syntax/macro_expansion.cpp
  src/syntax/parser.cpp
  src/syntax/reader.cpp
  src/diagnostics.cpp
)
lispb_unity_group(sources
  src/syntax/source_error.cpp
  src/syntax/source_location.cpp
  src/syntax/sources.cpp
  src/syntax/syntax.cpp
  src/syntax/tokens.cpp
)
lispb_unity_group(project
  src/project.cpp
  src/project_loader.cpp
)
lispb_unity_group(driver
  src/compiler.cpp
)
lispb_unity_group(publication
  src/compilation.cpp
  src/format_generated.cpp
  src/output.cpp
)
set_target_properties(lispb PROPERTIES UNITY_BUILD_MODE GROUP)
target_compile_definitions(lispb
  PRIVATE
    IOJ_CLANG_FORMAT_EXECUTABLE="${IOJ_CLANG_FORMAT_EXECUTABLE}"
)
target_include_directories(lispb
  PUBLIC
    include
)
target_link_libraries(lispb
  PUBLIC
    ioj_defaults
    ioj-core-headers
  PRIVATE
    ioj::codegen_pch
)
ioj_enable_warnings(lispb CODEGEN)

if(IOJ_LISPB_HOST_BUILD)
  add_subdirectory(cli)
  return()
endif()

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
    ioj_defaults
  PRIVATE
    ioj::codegen_pch
)
ioj_enable_warnings(lispb-form-output CODEGEN)
target_link_libraries(ioj PUBLIC lispb-form-output)

include("${PROJECT_SOURCE_DIR}/cmake/lispb_host_tool.cmake")

function(lispb_add_manifest_target target operation)
  set(commands)
  foreach(entry IN LISTS ARGN)
    list(APPEND commands COMMAND "$<TARGET_FILE:lispb-executable>" "${PROJECT_SOURCE_DIR}/lispb/project.lispb"
      --${operation} ${entry})
  endforeach()
  add_custom_target(${target}
    ${commands}
    DEPENDS lispb-executable
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
  )
endfunction()

add_subdirectory(tests)

# The CLI normally builds in the separate host tree. The assembly probes have no build target.
if(IOJ_ENABLE_CLANG_TIDY)
  add_library(lispb-tidy-sources OBJECT EXCLUDE_FROM_ALL)
  target_sources(lispb-tidy-sources
    PRIVATE
      cli/main.cpp
      tests/entity_id_performance_probes.cpp
      tests/packed_performance_probes.cpp
  )
  target_link_libraries(lispb-tidy-sources
    PRIVATE
      lispb
      codegen-generated-compile-fixture
      ioj
  )
endif()

set(code_modules
  compiler-ir compiler-schema project-schema sandbox-code cpp-compile-fixture ioj-soa-fixture
)
lispb_add_manifest_target(generate-code compile ${code_modules})
lispb_add_manifest_target(check-generated-code check ${code_modules})

add_subdirectory(benchmarks/soa)
