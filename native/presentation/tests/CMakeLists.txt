add_executable(native-presentation-tests)
target_sources(native-presentation-tests
  PRIVATE
    audio_source_library_tests.cpp
    radar_tests.cpp
    soft_target_tests.cpp
    observer_camera_tests.cpp
    spark_tests.cpp
)
target_link_libraries(native-presentation-tests
  PRIVATE
    native-presentation
    ioj::test_pch
)
ioj_stage_runtime_dependencies(native-presentation-tests)
ioj_native_test(native-presentation-tests native-presentation)
