add_custom_target(unreal-native-dependencies
  DEPENDS
    sbx-mimalloc
    native-core
    native-ismc
    native-ui
    native-presentation
    native-profiles
)
set_property(TARGET unreal-native-dependencies PROPERTY FOLDER "Sandbox/Unreal/Dependencies")

add_custom_target(unreal-generated-inputs
  DEPENDS
    check-generated-code
    check-generated-slate-code
    compile-ui-glow-material
    compile-world-soft-target-material
    compile-migrated-materials
    sandbox-material-gen
)
set_property(TARGET unreal-generated-inputs PROPERTY FOLDER "Sandbox/Unreal/Dependencies")

if(UE_CONFIGURATION STREQUAL "Development")
  set(game_binary_name "Sandbox")
else()
  set(game_binary_name "Sandbox-Win64-${UE_CONFIGURATION}")
endif()
set(game_binary_directory "${IOJ_UNREAL_PROJECT_DIR}/Binaries/Win64")
set(IOJ_GAME_DLL_NAME "${game_binary_name}.dll")
if(IOJ_SHIPPING_BENCHMARK)
  set(stock_game_directory "${game_binary_directory}")
  set(game_binary_directory "${CMAKE_CURRENT_BINARY_DIR}/shipping-game")
endif()
set(game_import_library "${game_binary_directory}/${game_binary_name}.lib")
set(game_dll "${game_binary_directory}/${IOJ_GAME_DLL_NAME}")
if(IOJ_SHIPPING_BENCHMARK)
  # Only the canonical Shipping tree builds the Unreal DLL and its UBT-facing libraries.
  add_custom_target(game
    BYPRODUCTS "${game_import_library}" "${game_dll}"
    COMMAND "${CMAKE_COMMAND}" --workflow --preset shipping
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${game_binary_directory}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${stock_game_directory}/${game_binary_name}.lib"
      "${stock_game_directory}/${IOJ_GAME_DLL_NAME}"
      "${game_binary_directory}"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "Refreshing the Shipping game DLL for the benchmark player"
    USES_TERMINAL
    VERBATIM
  )
else()
  add_unreal_target(editor SandboxEditor)
  add_unreal_target(game Sandbox BYPRODUCTS "${game_import_library}" "${game_dll}")
  add_dependencies(editor native-level-authoring-s7 sandbox-s7 native-simulation unreal-native-dependencies unreal-generated-inputs)
  add_dependencies(game unreal-native-dependencies check-generated-code)
  set_property(TARGET editor PROPERTY FOLDER "Sandbox/Unreal/Build")
endif()
set_property(TARGET game PROPERTY FOLDER "Sandbox/Unreal/Build")

add_library(ioj::unreal_game SHARED IMPORTED GLOBAL)
set_target_properties(ioj::unreal_game PROPERTIES
  IMPORTED_IMPLIB "${game_import_library}"
  IMPORTED_LOCATION "${game_dll}"
)
add_dependencies(ioj::unreal_game game)
set(agility_sdk "${UE_ROOT_ABSOLUTE}/Engine/Source/ThirdParty/Windows/AgilitySDK")
target_include_directories(ioj::unreal_game SYSTEM
  INTERFACE
    "${agility_sdk}/Include"
    "${agility_sdk}/1.618.5/Include"
)
target_compile_definitions(ioj::unreal_game INTERFACE D3D12_CORE_ENABLED=1)
target_sources(ioj::unreal_game
  INTERFACE
    "${UE_ROOT_ABSOLUTE}/Engine/Build/Windows/Resources/Default-Win64.manifest"
)

add_unreal_packaging_targets()
foreach(sandbox_unreal_packaging_target IN ITEMS
    cook
    cook-incremental
    stage
    archive
    verify-package)
  if(TARGET ${sandbox_unreal_packaging_target})
    set_property(TARGET ${sandbox_unreal_packaging_target}
      PROPERTY FOLDER "Sandbox/Unreal/Packaging")
  endif()
endforeach()
