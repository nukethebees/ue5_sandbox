set(sdl_main_definitions SDL_MAIN_HANDLED)
if(WIN32)
  add_subdirectory(tests)
endif()

add_executable(ioj-game WIN32)
add_dependencies(ioj-game game-version)
set_target_properties(ioj-game PROPERTIES 
  OUTPUT_NAME ioj
)

target_include_directories(ioj-game
  PRIVATE
    ..
    include
    "$<${genex_rc}:${CMAKE_C_STANDARD_INCLUDE_DIRECTORIES}>"
)

target_sources(ioj-game
  PRIVATE
    cli_args.cpp
    headless.cpp
    ioj_main.cpp
    "${IOJ_GAME_VERSION_DIR}/ioj.rc"
    main.cpp
    startup.cpp
    application.cpp
    application_command_manager.cpp
    menu_ui.cpp
    engine.cpp
    window.cpp
    windows/system.cpp
    windows/system_capabilities.cpp
)
target_compile_definitions(ioj-game
  PRIVATE
    ${sdl_main_definitions}
)
target_link_options(ioj-game
  PRIVATE
    /ENTRY:mainCRTStartup
)
target_link_libraries(ioj-game
  PRIVATE
    ioj
    CLI11::CLI11
    imgui
    SDL3::SDL3-static
    advapi32
    shell32
    ole32
    uuid
    user32
)
ioj_stage_runtime_dependencies(ioj-game)
