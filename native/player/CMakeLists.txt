add_executable(ioj-headless)
target_sources(ioj-headless
  PRIVATE
    headless_main.cpp
)
target_link_libraries(ioj-headless
  PRIVATE
    native-simulation-benchmark-lib
)
ioj_copy_runtime_dependencies(ioj-headless)
ioj_enable_warnings(ioj-headless)
ioj_apply_native_abi(ioj-headless)
set_target_properties(ioj-headless PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(WIN32)
  add_library(native-player-input STATIC)
  target_sources(native-player-input
    PRIVATE
      input/input_system.cpp
      input/physical/physical_input_system.cpp
  )
  target_include_directories(native-player-input
    PUBLIC
      ..
      include
  )
  target_compile_definitions(native-player-input PUBLIC SDL_MAIN_HANDLED)
  target_link_libraries(native-player-input
    PUBLIC
      native-simulation
      native-presentation-bridge
      SDL3::SDL3-static
  )
  ioj_enable_warnings(native-player-input)
  add_subdirectory(tests)
endif()

if(NOT IOJ_WITH_UNREAL)
  return()
endif()

add_executable(IojPlayer WIN32)
add_dependencies(IojPlayer game-version)
set_target_properties(IojPlayer PROPERTIES OUTPUT_NAME ioj)
target_include_directories(IojPlayer
  PRIVATE
    "$<$<COMPILE_LANGUAGE:RC>:${CMAKE_C_STANDARD_INCLUDE_DIRECTORIES}>"
)
target_sources(IojPlayer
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
target_link_options(IojPlayer
  PRIVATE
    /ENTRY:mainCRTStartup
)
target_link_libraries(IojPlayer
  PRIVATE
    native-simulation-benchmark-lib
    ioj::unreal_game
    CLI11::CLI11
    CpuFeatures::cpu_features
    native-player-input
    TBB::tbb
    advapi32
    comctl32
    native-level-authoring-s7
    native-profiles
    native-presentation
    native-presentation-bridge
    native-simulation
    sandbox::profiling-api
    sandbox::profiling
    sbx-mimalloc
    native-levels
    native-core
    ioj_build_configuration
    shell32
    ole32
    uuid
    user32
)
# FSandboxCoreModule owns the game process's profiler lifetime.
ioj_copy_runtime_dependencies(IojPlayer)
