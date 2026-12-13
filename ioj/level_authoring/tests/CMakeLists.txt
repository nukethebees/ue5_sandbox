add_executable(ioj-level-authoring-tests)
target_sources(ioj-level-authoring-tests
  PRIVATE
    level_authoring_tests.cpp
    definition_decoding_tests.cpp
    record_serialization_tests.cpp
)
target_compile_definitions(ioj-level-authoring-tests
  PRIVATE
    IOJ_LEVEL_SCRIPTS="${PROJECT_SOURCE_DIR}/LevelScripts"
)
target_link_libraries(ioj-level-authoring-tests
  PRIVATE
    ioj::test_pch
)

ioj_test(ioj-level-authoring-tests ioj-level-authoring)

add_executable(ioj-level-parser-tests)
target_sources(ioj-level-parser-tests
  PRIVATE
    parser_tests.cpp
    editor_tests.cpp
    level_validation_tests.cpp
)
ioj_test(ioj-level-parser-tests ioj-level-authoring)
