add_executable(native-player-input-tests)
ioj_stage_runtime_dependencies(native-player-input-tests)
target_sources(native-player-input-tests
  PRIVATE
    application_queue_tests.cpp
    sdl_input_tests.cpp
    pause_menu_tests.cpp
)
target_link_libraries(native-player-input-tests
  PRIVATE
    native-presentation
    native-presentation-bridge
    native-levels
    sbx-mimalloc
    native-player-input
    native-test-support
)
ioj_native_test(native-player-input-tests native-player-input)
set_tests_properties(native-player-input-tests PROPERTIES
  ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0xf00d/0x1234"
)
