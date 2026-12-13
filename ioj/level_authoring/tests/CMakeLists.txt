add_executable(native-level-authoring-tests)
ioj_stage_runtime_dependencies(native-level-authoring-tests)
target_sources(native-level-authoring-tests
  PRIVATE
    level_authoring_tests.cpp
    definition_decoding_tests.cpp
    record_serialization_tests.cpp
)
target_compile_definitions(native-level-authoring-tests
  PRIVATE
    IOJ_LEVEL_SCRIPTS="${PROJECT_SOURCE_DIR}/LevelScripts"
)
target_link_libraries(native-level-authoring-tests
  PRIVATE
    native-level-authoring-s7
    native-test-support
    sandbox-s7
    sandbox::native_defaults
    ioj::test_pch
)

ioj_native_test(native-level-authoring-tests native-level-authoring)

add_executable(native-level-parser-tests)
ioj_stage_runtime_dependencies(native-level-parser-tests)
target_sources(native-level-parser-tests
  PRIVATE
    parser_tests.cpp
    editor_tests.cpp
    level_validation_tests.cpp
)
target_link_libraries(native-level-parser-tests
  PRIVATE
    native-level-authoring
    native-test-support
)
ioj_native_test(native-level-parser-tests native-level-authoring)
