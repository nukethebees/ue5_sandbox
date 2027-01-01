if(WIN32)
  add_subdirectory(tests)
endif()

add_executable(ioj-game WIN32)
add_dependencies(ioj-game game-version)
set_target_properties(ioj-game PROPERTIES 
  OUTPUT_NAME ioj
)

# Isolate CLI11's exception handling from the exception-free game.
add_library(ioj-cli OBJECT)
target_sources(ioj-cli
  PRIVATE
    cli_args.cpp
)
target_compile_options(ioj-cli
  PRIVATE
    ${exceptions_enabled}
)
target_link_libraries(ioj-cli
  PRIVATE
    ioj::common
    ioj::core_pch
    ioj::warnings
    bee-form-output
    CLI11::CLI11
)

foreach(target IN ITEMS ioj ioj-cli)
  target_include_directories(${target}
    PRIVATE
      ..
      include
  )
endforeach()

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
    ioj-cli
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
