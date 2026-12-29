add_executable(ioj-profiles-tests)
target_sources(ioj-profiles-tests
  PRIVATE
    profile_tests.cpp
    profile_persistence_tests.cpp
    browser_tests.cpp
    progression_tests.cpp
)
target_link_libraries(ioj-profiles-tests
  PRIVATE
    ioj::level_scripts
    ioj::test_pch
)
ioj_test(ioj-profiles-tests ioj-profiles)
