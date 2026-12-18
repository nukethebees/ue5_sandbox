ioj_find_llvm_tool(IOJ_CLANG_FORMAT_EXECUTABLE clang-format)

add_library(lispb STATIC)
target_sources(lispb
  PRIVATE
    ../core/src/require.cpp
    src/strings.cpp
    src/cpp_declaration_id.cpp
    src/cpp_files.cpp
    src/cpp_ir.cpp
    src/cpp_renderer.cpp
    src/cpp_types.cpp
    src/environment_guard.cpp
    src/environments.cpp
    src/include.cpp
    src/modules.cpp
    src/node_list_builder.cpp
    src/render_context.cpp
    src/render_state.cpp
    src/bit_layout.cpp
    src/child_occurrences.cpp
    src/complete_dependencies.cpp
    src/cpp_export.cpp
    src/cpp_string.cpp
    src/declaration_schema.cpp
    src/enum_accessor_lowering.cpp
    src/enum_domains.cpp
    src/enum_array_lowering.cpp
    src/enum_lowering.cpp
    src/enumerators.cpp
    src/facade_lowering.cpp
    src/format_expansion.cpp
    src/functions.cpp
    src/generator.cpp
    src/lowering_context.cpp
    src/lowering_utils.cpp
    src/module_assembly.cpp
    src/packed_integer_value.cpp
    src/packed_named_codes.cpp
    src/packed_projection.cpp
    src/packed_value_lowering.cpp
    src/parameters.cpp
    src/record_fields.cpp
    src/record_group_lowering.cpp
    src/record_lowering.cpp
    src/record_reader_lowering.cpp
    src/schema_analysis.cpp
    src/setting_categories.cpp
    src/setting_controls.cpp
    src/settings.cpp
    src/settings_lowering.cpp
    src/soa_api.cpp
    src/soa_body.cpp
    src/soa_lowering.cpp
    src/soa_mask_dimensions.cpp
    src/soa_columns.cpp
    src/source_formatter.cpp
    src/string_enum_parser.cpp
    src/type_graph.cpp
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
  src/evaluator.cpp
  src/fields.cpp
  src/lexer.cpp
  src/macro_expansion.cpp
  src/parser.cpp
  src/reader.cpp
  src/diagnostic_reader.cpp
  src/diagnostics.cpp
)
lispb_unity_group(sources
  src/forms.cpp
  src/macro_expansions.cpp
  src/source_location.cpp
  src/sources.cpp
  src/tokens.cpp
)
lispb_unity_group(driver
  src/compiler.cpp
  src/documentation.cpp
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
    src/form_builder.cpp
    src/sexpr_ir.cpp
    src/sexpr_renderer.cpp
)
target_include_directories(lispb-form-output
  PUBLIC
    include
)
target_link_libraries(lispb-form-output
  PUBLIC
    ioj_defaults
    ioj-core-headers
  PRIVATE
    ioj::codegen_pch
)
ioj_enable_warnings(lispb-form-output CODEGEN)
target_link_libraries(ioj PUBLIC lispb-form-output)

include("${PROJECT_SOURCE_DIR}/cmake/lispb_host_tool.cmake")

set(schema lispb/schema)
set(compiler_schema ioj/lispb/schema)
set(compiler_output ioj/lispb/include/lispb)
set(fixture_output ioj/lispb/tests/compile_fixture/generated)
set(soa_output ioj/lispb/tests/soa)
set(inventories
  --other-root .
  --other-root ${compiler_output}
  --other-root ${compiler_output}/cpp
  --other-root ${fixture_output}
  --other-root ${soa_output}
)

set(compiler_ir
  compiler-ir ${compiler_output}/cpp ${inventories} --
  ${schema}/packed-flags.lispb
  ${schema}/serialized-values.lispb
  ${compiler_schema}/compiler-ir-schema.lispb
  ${compiler_schema}/compiler-types.lispb
  ${schema}/common-scalars.lispb
  ${compiler_schema}/cpp-ir-builder.lispb
)
set(compiler_tables
  compiler-schema ${compiler_output} ${inventories} --
  ${schema}/packed-flags.lispb
  ${compiler_schema}/compiler-types.lispb
  ${schema}/common-scalars.lispb
  ${compiler_schema}/compiler-schema.lispb
)
set(compiler_language
  project-schema ${compiler_output} ${inventories} --
  ${schema}/packed-flags.lispb
  ${compiler_schema}/compiler-diagnostics.lispb
  ${schema}/common-scalars.lispb
  ${compiler_schema}/project-schema.lispb
)
set(sandbox_code
  sandbox-code . ${inventories}
  --reference LevelScripts/Settings/REFERENCE.md settings application user-settings spark-range --
  ${schema}/common-scalars.lispb
  ${schema}/ioj-entity-type.lispb
  ${schema}/ioj-entity-id.lispb
  ${schema}/packed-flags.lispb
  ${schema}/s7-settings-records.lispb
  ${schema}/sandbox-types.lispb
  ${schema}/fighter-navigation-types.lispb
  ${schema}/ioj-simulation-enums.lispb
  ${schema}/serialized-values.lispb
  ${schema}/ioj-levels.lispb
  ${schema}/ioj-simulation-model.lispb
  ${schema}/expression-types.lispb
  ${schema}/level-inputs.lispb
  ${schema}/profile-saves.lispb
  ${schema}/expression-handles.lispb
  ${schema}/packed-index-handle.lispb
  ${schema}/latch-types.lispb
  ${schema}/timer-types.lispb
  ${schema}/level-logic-handles.lispb
  ${schema}/player-input.lispb
  ${schema}/application-work.lispb
  ${schema}/cpu-simd-capabilities.lispb
  ${schema}/s7-presentation-settings.lispb
  ${schema}/s7-starfield-settings.lispb
  ${schema}/simulation-settings.lispb
  ${schema}/ioj-vectors.lispb
  ${schema}/query-results.lispb
  ${schema}/ioj-traces.lispb
  ${schema}/ioj-collision.lispb
  ${schema}/ioj-entity-cell-data.lispb
  ${schema}/ioj-world-aabbs.lispb
  ${schema}/ioj-entity-life-state.lispb
  ${schema}/ioj-direct-damage-events.lispb
  ${schema}/ioj-entity-death-info.lispb
  ${schema}/sim-tick.lispb
  ${schema}/ioj-entity-history.lispb
  ${schema}/task-handles.lispb
  ${schema}/task-instruction.lispb
  ${schema}/health.lispb
  ${schema}/level-events.lispb
  ${schema}/collision-scalars.lispb
  ${schema}/ioj-rotators.lispb
  ${schema}/level-definition.lispb
  ${schema}/batch-game.lispb
  ${schema}/sandbox-ismc.lispb
  ${schema}/phase-interface.lispb
  ${schema}/player-facades.lispb
  ${schema}/lasers-facades.lispb
  ${schema}/capital-ships-facades.lispb
  ${schema}/fighters-facades.lispb
  ${schema}/turrets-facades.lispb
  ${schema}/settings.lispb
  lispb/entries/sandbox-code.lispb
)

function(lispb_add_target target operation)
  set(commands)
  foreach(inputs IN LISTS ARGN)
    list(APPEND commands
      COMMAND "$<TARGET_FILE:lispb-executable>" --${operation} ${${inputs}}
    )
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

set(compilations
  compiler_ir
  compiler_tables
  compiler_language
  sandbox_code
  compile_fixture
  soa_fixture
)
lispb_add_target(generate-code compile ${compilations})
lispb_add_target(check-generated-code check ${compilations})

add_subdirectory(benchmarks/soa)
