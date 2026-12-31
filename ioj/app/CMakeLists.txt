set(sdl_main_definitions SDL_MAIN_HANDLED)
if(WIN32)
  add_subdirectory(tests)
endif()

add_executable(ioj-game WIN32)
add_dependencies(ioj-game game-version)
set_target_properties(ioj-game PROPERTIES 
  OUTPUT_NAME ioj
)

target_include_directories(ioj-exceptions
  PRIVATE
    ..
    include
)

target_sources(ioj-exceptions
  PRIVATE
    cli_args.cpp
    headless.cpp
    ioj_main.cpp
    startup.cpp
    application.cpp
    application_command_manager.cpp
    menu_ui.cpp
    engine.cpp
    window.cpp
    windows/system.cpp
    windows/system_capabilities.cpp
)
set_source_files_properties(startup.cpp
  TARGET_DIRECTORY ioj-exceptions
  PROPERTIES
    COMPILE_DEFINITIONS ${sdl_main_definitions}
    SKIP_PRECOMPILE_HEADERS ON
)
target_link_libraries(ioj-exceptions
  PRIVATE
    CLI11::CLI11
    imgui
    advapi32
    shell32
    ole32
    uuid
    user32
)

target_sources(ioj-game
  PRIVATE
    main.cpp
    "${IOJ_GAME_VERSION_DIR}/ioj.rc"
)
target_include_directories(ioj-game
  PRIVATE
    "$<${genex_rc}:${CMAKE_C_STANDARD_INCLUDE_DIRECTORIES}>"
)
target_link_options(ioj-game
  PRIVATE
    /ENTRY:mainCRTStartup
)
target_link_libraries(ioj-game
  PRIVATE
    ioj
)
ioj_stage_runtime_dependencies(ioj-game)
