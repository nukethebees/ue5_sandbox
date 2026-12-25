add_executable(ioj-headless)
target_sources(ioj-headless
  PRIVATE
    headless_main.cpp
)
target_link_libraries(ioj-headless
  PRIVATE
    ioj
)
ioj_copy_runtime_dependencies(ioj-headless)
ioj_enable_warnings(ioj-headless)
ioj_apply_abi(ioj-headless)
set_target_properties(ioj-headless PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(WIN32)
  target_sources(ioj-exceptions
    PRIVATE
      input/input_system.cpp
      input/physical/physical_input_system.cpp
  )
  target_include_directories(ioj-common
    INTERFACE
      include
  )
  foreach(target IN ITEMS ioj ioj-exceptions)
    target_include_directories(${target}
      PRIVATE
        ..
    )
  endforeach()
  set_source_files_properties(input/input_system.cpp input/physical/physical_input_system.cpp
    TARGET_DIRECTORY ioj
    PROPERTIES
      COMPILE_DEFINITIONS SDL_MAIN_HANDLED
      SKIP_PRECOMPILE_HEADERS ON
  )
  ioj_link_private_libraries(SDL3::SDL3-static)
  add_subdirectory(tests)
endif()

if(NOT IOJ_WITH_UNREAL)
  return()
endif()

add_executable(ioj-game WIN32)
add_dependencies(ioj-game game-version)
set_target_properties(ioj-game PROPERTIES OUTPUT_NAME ioj)
target_include_directories(ioj-game
  PRIVATE
    ..
    "$<$<COMPILE_LANGUAGE:RC>:${CMAKE_C_STANDARD_INCLUDE_DIRECTORIES}>"
)
target_sources(ioj-game
  PRIVATE
    "${IOJ_GAME_VERSION_DIR}/ioj.rc"
    main.cpp
    startup.cpp
    windows/benchmark.cpp
    cli_args.cpp
    application.cpp
    application_level.cpp
    application_benchmark.cpp
    application_menu.cpp
    menu_ui.cpp
    application_profiles.cpp
    application_settings.cpp
    engine.cpp
    windows/engine.cpp
    window.cpp
    windows/window.cpp
    display.cpp
    windows/system.cpp
    windows/system_capabilities.cpp
)
target_compile_definitions(ioj-game PRIVATE SDL_MAIN_HANDLED)
target_link_options(ioj-game
  PRIVATE
    /ENTRY:mainCRTStartup
)
target_link_libraries(ioj-game
  PRIVATE
    ioj
    ioj::unreal_game
    imgui
    CLI11::CLI11
    CpuFeatures::cpu_features
    SDL3::SDL3-static
    advapi32
    comctl32
    shell32
    ole32
    uuid
    user32
)
# FSandboxCoreModule owns the game process's profiler lifetime.
ioj_copy_runtime_dependencies(ioj-game)
