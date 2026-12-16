add_executable(ioj-profiles-tests)
target_sources(ioj-profiles-tests
  PRIVATE
    profile_tests.cpp
    profile_storage_tests.cpp
    browser_tests.cpp
    progression_tests.cpp
    level_score_tests.cpp
)
target_compile_definitions(ioj-profiles-tests
  PRIVATE
    IOJ_LEVEL_SCRIPTS="${PROJECT_SOURCE_DIR}/LevelScripts"
)
target_link_libraries(ioj-profiles-tests
  PRIVATE
    ioj::test_pch
)
ioj_test(ioj-profiles-tests ioj-profiles)
