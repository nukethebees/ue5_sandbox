add_executable(ioj-app-input-tests)
target_sources(ioj-app-input-tests
  PRIVATE
    game_paths_tests.cpp
    sdl_input_tests.cpp
    level_session_tests.cpp
)
target_link_libraries(ioj-app-input-tests
  PRIVATE
    ioj::sdl
)
ioj_test(ioj-app-input-tests ioj-app-input)
set_tests_properties(ioj-app-input-tests PROPERTIES
  ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0xf00d/0x1234"
)
target_include_directories(ioj-app-input-tests
  PRIVATE
    ../..
    ../include
)
