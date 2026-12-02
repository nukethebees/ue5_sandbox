set(host_directory "${PROJECT_SOURCE_DIR}/native/player")
add_executable(IojPlayer WIN32)
add_dependencies(IojPlayer game-version)
set_target_properties(IojPlayer PROPERTIES OUTPUT_NAME ioj)
target_include_directories(IojPlayer
  PRIVATE
    "${PROJECT_SOURCE_DIR}/native"
    "${host_directory}/include"
    "$<$<COMPILE_LANGUAGE:RC>:${CMAKE_C_STANDARD_INCLUDE_DIRECTORIES}>"
)
set(agility_sdk "${UE_ROOT_ABSOLUTE}/Engine/Source/ThirdParty/Windows/AgilitySDK")
target_include_directories(IojPlayer SYSTEM
  PRIVATE
    "${agility_sdk}/Include"
    "${agility_sdk}/1.618.5/Include"
)
target_compile_definitions(IojPlayer
  PRIVATE
    D3D12_CORE_ENABLED=1
    SDL_MAIN_HANDLED
)
target_sources(IojPlayer
  PRIVATE
    "${IOJ_GAME_VERSION_DIR}/ioj.rc"
    "${UE_ROOT_ABSOLUTE}/Engine/Build/Windows/Resources/Default-Win64.manifest"
    "${host_directory}/main.cpp"
    "${host_directory}/cli_args.cpp"
    "${host_directory}/application.cpp"
    "${host_directory}/application_menu.cpp"
    "${host_directory}/application_profiles.cpp"
    "${host_directory}/application_settings.cpp"
    "${host_directory}/input/input_system.cpp"
    "${host_directory}/input/physical/physical_input_system.cpp"
    "${host_directory}/level_controls.cpp"
    "${host_directory}/engine.cpp"
    "${host_directory}/windows/engine.cpp"
    "${host_directory}/window.cpp"
    "${host_directory}/windows/window.cpp"
    "${host_directory}/display.cpp"
    "${host_directory}/windows/system.cpp"
    "${host_directory}/windows/system_capabilities.cpp"
)
target_link_options(IojPlayer
  PRIVATE
    /ENTRY:mainCRTStartup
)
target_link_libraries(IojPlayer
  PRIVATE
    ioj::native_policy
    "${game_import_library}"
    CLI11::CLI11
    CpuFeatures::cpu_features
    SDL3::SDL3-static
    TBB::tbb
    advapi32
    comctl32
    native-level-authoring-s7
    native-profiles
    native-presentation-bridge
    native-simulation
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

add_dependencies(IojPlayer game)
