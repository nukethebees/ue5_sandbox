add_executable(ioj-presentation-tests)
target_sources(ioj-presentation-tests
  PRIVATE
    observer_camera_tests.cpp
)
target_link_libraries(ioj-presentation-tests
  PRIVATE
    ioj::test_pch
)
ioj_test(ioj-presentation-tests ioj-presentation)
