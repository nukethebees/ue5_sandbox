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

add_library(bee STATIC)
target_sources(bee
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
  target_link_libraries(bee
    PRIVATE
      onecore
  )
endif()

target_compile_definitions(bee
  PRIVATE
    IOJ_CLANG_FORMAT_EXECUTABLE="${IOJ_CLANG_FORMAT_EXECUTABLE}"
)
target_include_directories(bee
  PUBLIC
    include
)
target_link_libraries(bee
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
install(TARGETS bee-executable
  RUNTIME DESTINATION bin COMPONENT bee EXCLUDE_FROM_ALL
)

add_library(bee-form-output OBJECT)
target_sources(bee-form-output
  PRIVATE
    src/form_builder.cpp
    src/sexpr_ir.cpp
    src/sexpr_renderer.cpp
)
target_include_directories(bee-form-output
  PUBLIC
    include
)
target_link_libraries(bee-form-output
  PUBLIC
    ioj::defaults
    ioj::core_headers
  PRIVATE
    ioj::codegen_pch
    ioj::warnings
    ioj::codegen_warnings
)
target_link_libraries(ioj PUBLIC bee-form-output)

set(schema bee/schema)
set(compiler_schema ioj/bee/schema)
set(compiler_output ioj/bee/include/bee)
set(fixture_output ioj/bee/tests/compile_fixture/generated)
set(soa_output ioj/bee/tests/soa)

set(compiler_ir
  ${compiler_output}/cpp --
  ${schema}/packed-flags.bee
  ${schema}/serialized-values.bee
  ${compiler_schema}/compiler-ir-schema.bee
)
set(compiler_language
  ${compiler_output} --
  ${schema}/packed-flags.bee
  ${compiler_schema}/compiler-diagnostics.bee
  ${schema}/common-scalars.bee
  ${compiler_schema}/project-schema.bee
  ${compiler_schema}/compiler-schema.bee
)
set(sandbox_code
  . --
  ${schema}/common-scalars.bee
  ${schema}/index-span.bee
  ${schema}/ioj-entity-type.bee
  ${schema}/ioj-entity-id.bee
  ${schema}/packed-flags.bee
  ${schema}/file-attributes.bee
  ${schema}/settings-records.bee
  ${schema}/sandbox-types.bee
  ${schema}/fighter-navigation-types.bee
  ${schema}/ioj-simulation-enums.bee
  ${schema}/serialized-values.bee
  ${schema}/ioj-levels.bee
  ${schema}/ioj-simulation-model.bee
  ${schema}/expression-types.bee
  ${schema}/level-inputs.bee
  ${schema}/expression-handles.bee
  ${schema}/packed-index-handle.bee
  ${schema}/latch-types.bee
  ${schema}/timer-types.bee
  ${schema}/level-logic-handles.bee
  ${schema}/player-input.bee
  ${schema}/string-id.bee
  ${schema}/application-error.bee
  ${schema}/application-command.bee
  ${schema}/s7-presentation-settings.bee
  ${schema}/s7-starfield-settings.bee
  ${schema}/simulation-settings.bee
  ${schema}/ioj-vectors.bee
  ${schema}/ioj-collision.bee
  ${schema}/ioj-entity-life-state.bee
  ${schema}/ioj-health-changes.bee
  ${schema}/ioj-entity-death-info.bee
  ${schema}/sim-tick.bee
  ${schema}/ioj-entity-history.bee
  ${schema}/task-handles.bee
  ${schema}/task-instruction.bee
  ${schema}/health.bee
  ${schema}/level-events.bee
  ${schema}/ioj-rotators.bee
  ${schema}/level-definition.bee
  ${schema}/batch-game.bee
  ${schema}/simulation-storage.bee
  ${schema}/settings.bee
)

function(bee_add_generation group)
  if(IOJ_BEE_BOOTSTRAP)
    return()
  endif()

  set(inputs ${${group}})
  list(POP_FRONT inputs output_root separator)
  set(sources ${inputs})
  list(TRANSFORM sources PREPEND "${PROJECT_SOURCE_DIR}/")
  set(header "${CMAKE_CURRENT_BINARY_DIR}/${group}.stamp.h")
  add_custom_command(
    OUTPUT "${header}"
    COMMAND host-bee --compile ${output_root} -- ${inputs}
    COMMAND "${CMAKE_COMMAND}" -E touch "${header}"
    DEPENDS host-bee ${sources}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "Generating Bee ${group}"
    VERBATIM
  )
  add_custom_target(generate-${group} DEPENDS "${header}")
  set_property(TARGET generate-${group} PROPERTY BEE_HEADER "${header}")
endfunction()

function(bee_use_generation target visibility)
  if(IOJ_BEE_BOOTSTRAP)
    return()
  endif()

  # Ordering alone lets Ninja consider existing objects clean before Bee writes headers.
  foreach(group IN LISTS ARGN)
    add_dependencies(${target} generate-${group})
    get_target_property(header generate-${group} BEE_HEADER)
    if(IOJ_IS_CLANG_CL)
      set(include_option "/FI${header}")
    else()
      set(include_option "SHELL:-include \"${header}\"")
    endif()
    target_compile_options(${target}
      ${visibility}
        "$<${genex_cxx}:${include_option}>"
    )
  endforeach()
endfunction()

bee_add_generation(compiler_ir)
bee_add_generation(compiler_language)
bee_add_generation(sandbox_code)
bee_use_generation(ioj-core-headers INTERFACE sandbox_code)
bee_use_generation(bee PUBLIC compiler_ir compiler_language)
ioj_add_generated_static_checks(bee "compiler_ir;compiler_language" "${CMAKE_CURRENT_SOURCE_DIR}/include/bee")

function(bee_add_target target operation)
  set(commands)
  foreach(inputs IN LISTS ARGN)
    list(APPEND commands
      COMMAND host-bee --${operation} ${${inputs}}
    )
  endforeach()
  add_custom_target(${target}
    ${commands}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
  )
endfunction()

add_subdirectory(tests)

# The assembly probes have no build target.
if(IOJ_ENABLE_CLANG_TIDY)
  add_library(bee-tidy-sources OBJECT EXCLUDE_FROM_ALL)
  target_sources(bee-tidy-sources
    PRIVATE
      tests/entity_id_performance_probes.cpp
      tests/packed_performance_probes.cpp
  )
  target_link_libraries(bee-tidy-sources
    PRIVATE
      bee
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
bee_add_target(generate-code compile ${compilations})
bee_add_target(check-generated-code check ${compilations})
bee_add_target(check-ioj-test-code check ${compilations})
if(NOT IOJ_BEE_BOOTSTRAP)
  foreach(group IN LISTS compilations)
    add_dependencies(check-ioj-test-code generate-${group})
  endforeach()
endif()
add_dependencies(ioj-tests check-ioj-test-code)

add_subdirectory(benchmarks/soa)
