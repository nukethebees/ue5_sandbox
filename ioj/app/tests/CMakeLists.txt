add_executable(ioj-app-input-tests)
target_sources(ioj-app-input-tests
  PRIVATE
    application_command_manager_tests.cpp
    menu_ui_tests.cpp
    sdl_input_tests.cpp
    pause_menu_tests.cpp
    ../application_command_manager.cpp
    ../menu_ui.cpp
)
target_link_libraries(ioj-app-input-tests
  PRIVATE
    imgui
    SDL3::SDL3-static
)
ioj_test(ioj-app-input-tests ioj-app-input)
set_tests_properties(ioj-app-input-tests PROPERTIES
  ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0xf00d/0x1234"
)
target_include_directories(ioj-app-input-tests PRIVATE ../..)
target_compile_definitions(ioj-app-input-tests
  PRIVATE
    ${sdl_main_definitions}
)
