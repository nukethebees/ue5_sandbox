ioj_find_llvm_tool(IOJ_CLANG_FORMAT_EXECUTABLE clang-format)

set(independent_core_sources
  ../core/src/file_manager.cpp
  ../core/src/files.cpp
  ../core/src/linear_search_vectorised.cpp
  ../core/src/memory_resource.cpp
  ../core/src/paths.cpp
  ../core/src/string_lookup.cpp
  ../core/src/strings.cpp
)
set_source_files_properties(${independent_core_sources}
  PROPERTIES
    COMPILE_OPTIONS "${exceptions_disabled}"
    SKIP_PRECOMPILE_HEADERS ON
)

add_library(lispb STATIC)
target_sources(lispb
  PRIVATE
    ${independent_core_sources}
    ../core/src/require.cpp
    ../core/src/virtual_region.cpp
    src/cpp_declaration_id.cpp
    src/cpp_ir.cpp
    src/cpp_renderer.cpp
    src/cpp_types.cpp
    src/environment_guard.cpp
    src/environments.cpp
    src/ids_check.cpp
    src/include.cpp
    src/node_list_builder.cpp
    src/render_state.cpp
    src/cpp_export.cpp
    src/cpp_string.cpp
    src/declaration_names.cpp
    src/enum_lowering.cpp
    src/enums.cpp
    src/file_formatter.cpp
    src/lowering_context.cpp
    src/lowering_utils.cpp
    src/module_assembly.cpp
    src/module_lowerer.cpp
    src/module_renderer.cpp
    src/packed_integer_value.cpp
    src/packed_value_lowering.cpp
    src/record_lowering.cpp
    src/record_reader_lowering.cpp
    src/s7_exports.cpp
    src/soa_lowering.cpp
    src/source_formatter.cpp
    src/string_enum_parser.cpp
    src/type_graph.cpp
    src/type_layouts.cpp
    src/validation.cpp
    src/module_lookups.cpp
    src/lexer.cpp
    src/macro_evaluator.cpp
    src/parser.cpp
    src/reader.cpp
    src/diagnostic_reader.cpp
    src/diagnostics.cpp
    src/forms.cpp
    src/macro_expansions.cpp
    src/source_location.cpp
    src/sources.cpp
    src/tokens.cpp
    src/compiler.cpp
    src/interpreter.cpp
    src/format_generated.cpp
    src/output.cpp
)
if(WIN32)
  target_link_libraries(lispb
    PRIVATE
      onecore
  )
endif()

ioj_add_generated_static_checks(lispb "${CMAKE_CURRENT_SOURCE_DIR}/include/lispb")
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
    ioj::defaults
    ioj::core_headers
  PRIVATE
    hwy
    ioj::codegen_pch
    ioj::warnings
    ioj::codegen_warnings
)

add_subdirectory(cli EXCLUDE_FROM_ALL)
install(TARGETS lispb-executable
  RUNTIME DESTINATION bin COMPONENT lispb EXCLUDE_FROM_ALL
)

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
    ioj::defaults
    ioj::core_headers
  PRIVATE
    ioj::codegen_pch
    ioj::warnings
    ioj::codegen_warnings
)
target_link_libraries(ioj PUBLIC lispb-form-output)
target_link_libraries(ioj-exceptions
  PRIVATE
    lispb-form-output
)

set(schema lispb/schema)
set(compiler_schema ioj/lispb/schema)
set(compiler_output ioj/lispb/include/lispb)
set(fixture_output ioj/lispb/tests/compile_fixture/generated)
set(soa_output ioj/lispb/tests/soa)

set(compiler_ir
  ${compiler_output}/cpp --
  ${schema}/packed-flags.lispb
  ${schema}/serialized-values.lispb
  ${compiler_schema}/compiler-ir-schema.lispb
)
set(compiler_language
  ${compiler_output} --
  ${schema}/packed-flags.lispb
  ${compiler_schema}/compiler-diagnostics.lispb
  ${schema}/common-scalars.lispb
  ${compiler_schema}/project-schema.lispb
  ${compiler_schema}/compiler-schema.lispb
)
set(sandbox_code
  . --
  ${schema}/common-scalars.lispb
  ${schema}/index-span.lispb
  ${schema}/ioj-entity-type.lispb
  ${schema}/ioj-entity-id.lispb
  ${schema}/packed-flags.lispb
  ${schema}/file-attributes.lispb
  ${schema}/settings-records.lispb
  ${schema}/sandbox-types.lispb
  ${schema}/fighter-navigation-types.lispb
  ${schema}/ioj-simulation-enums.lispb
  ${schema}/serialized-values.lispb
  ${schema}/ioj-levels.lispb
  ${schema}/ioj-simulation-model.lispb
  ${schema}/expression-types.lispb
  ${schema}/level-inputs.lispb
  ${schema}/expression-handles.lispb
  ${schema}/packed-index-handle.lispb
  ${schema}/latch-types.lispb
  ${schema}/timer-types.lispb
  ${schema}/level-logic-handles.lispb
  ${schema}/player-input.lispb
  ${schema}/string-id.lispb
  ${schema}/application-error.lispb
  ${schema}/application-command.lispb
  ${schema}/cpu-simd-capabilities.lispb
  ${schema}/s7-presentation-settings.lispb
  ${schema}/s7-starfield-settings.lispb
  ${schema}/simulation-settings.lispb
  ${schema}/ioj-vectors.lispb
  ${schema}/ioj-collision.lispb
  ${schema}/ioj-entity-life-state.lispb
  ${schema}/ioj-health-changes.lispb
  ${schema}/ioj-entity-death-info.lispb
  ${schema}/sim-tick.lispb
  ${schema}/ioj-entity-history.lispb
  ${schema}/task-handles.lispb
  ${schema}/task-instruction.lispb
  ${schema}/health.lispb
  ${schema}/level-events.lispb
  ${schema}/ioj-rotators.lispb
  ${schema}/level-definition.lispb
  ${schema}/batch-game.lispb
  ${schema}/simulation-storage.lispb
  ${schema}/sandbox-ismc.lispb
  ${schema}/settings.lispb
)

function(lispb_add_target target operation)
  set(commands)
  foreach(inputs IN LISTS ARGN)
    list(APPEND commands
      COMMAND "${lispb_executable}" --${operation} ${${inputs}}
    )
  endforeach()
  add_custom_target(${target}
    ${commands}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
  )
  add_dependencies(${target} lispb-release)
endfunction()

add_subdirectory(tests)

# The assembly probes have no build target.
if(IOJ_ENABLE_CLANG_TIDY)
  add_library(lispb-tidy-sources OBJECT EXCLUDE_FROM_ALL)
  target_sources(lispb-tidy-sources
    PRIVATE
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
  compiler_language
  sandbox_code
  compile_fixture
  soa_fixture
)
lispb_add_target(generate-code compile ${compilations})
lispb_add_target(check-generated-code check ${compilations})

add_subdirectory(benchmarks/soa)
