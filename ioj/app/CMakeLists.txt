if(WIN32)
  add_subdirectory(tests)
endif()

add_executable(ioj-game WIN32)
add_dependencies(ioj-game game-version)
set_target_properties(ioj-game PROPERTIES 
  OUTPUT_NAME ioj
)

foreach(target IN ITEMS ioj ioj-exceptions)
  target_include_directories(${target}
    PRIVATE
      ..
      include
  )
endforeach()

target_sources(ioj-exceptions
  PRIVATE
    cli_args.cpp
)
target_link_libraries(ioj-exceptions PRIVATE CLI11::CLI11)

target_sources(ioj
  PRIVATE
    ioj_main.cpp
    application.cpp
    application_command_manager.cpp
    application_errors.cpp
    game_paths.cpp
    menu_ui.cpp
    engine.cpp
    window.cpp
    windows/system.cpp
)
target_link_libraries(ioj
  PRIVATE
    imgui
    user32
)

target_sources(ioj-game
  PRIVATE
    main.cpp
    "${IOJ_GAME_VERSION_DIR}/ioj.rc"
)
target_compile_options(ioj-game
  PRIVATE
    "$<${genex_cxx}:${exceptions_disabled}>"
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
