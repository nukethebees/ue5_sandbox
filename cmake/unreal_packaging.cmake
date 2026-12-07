include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/validate_arguments.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/unreal_arguments.cmake")

function(add_unreal_build_cook_run_target target_name)
  cmake_parse_arguments(PARSE_ARGV 1 uat "" "COMMENT;SHIPPING_OUTPUT" "ARGUMENTS")

  ioj_validate_arguments(uat "add_unreal_build_cook_run_target(${target_name})" COMMENT)

  set(clean_output)
  if(UE_CONFIGURATION STREQUAL "Shipping" AND uat_SHIPPING_OUTPUT)
    set(clean_output COMMAND "${CMAKE_COMMAND}"
      "-Dconfiguration_root=${IOJ_GAME_CONFIGURATION_ROOT}"
      "-Doutput=${uat_SHIPPING_OUTPUT}"
      -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/clean_shipping_output.cmake")
  endif()

  add_custom_target(${target_name}
    ${clean_output}
    COMMAND
      "${CMAKE_COMMAND}" -E env
      "IOJ_NATIVE_TOOLCHAIN=${IOJ_NATIVE_TOOLCHAIN}"
      cmd.exe /d /c call "${UE_RUN_UAT_SCRIPT}" BuildCookRun
      "-project=${IOJ_UPROJECT}"
      -target=Sandbox
      "-targetplatform=${UE_PLATFORM}"
      "-clientconfig=${UE_CONFIGURATION}"
      -skipbuild
      -nop4
      -unattended
      -utf8output
      ${uat_ARGUMENTS}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "${uat_COMMENT}"
    USES_TERMINAL
    VERBATIM
  )
endfunction()

function(add_unreal_packaging_targets)
  if(NOT UE_PLATFORM STREQUAL "Win64")
    message(FATAL_ERROR
      "The initial Unreal packaging targets support UE_PLATFORM=Win64 only. "
      "Got '${UE_PLATFORM}'.")
  endif()

  sandbox_make_unreal_cook_arguments(cook_arguments
    "${UE_DEVELOPMENT_EDITOR_CMD_EXE}" "${IOJ_GAME_COOK_DIRECTORY}")

  if(UE_CONFIGURATION STREQUAL "Development")
    add_unreal_build_cook_run_target(cook
      COMMENT "Clean-cooking Sandbox content for ${UE_PLATFORM}"
      ARGUMENTS ${cook_arguments} -clean
    )
    add_dependencies(cook editor)

    add_unreal_build_cook_run_target(cook-incremental
      COMMENT "Incrementally cooking Sandbox content for ${UE_PLATFORM}"
      ARGUMENTS ${cook_arguments} -iterate
    )
    add_dependencies(cook-incremental editor)
  endif()

  sandbox_make_unreal_container_arguments(container_arguments
    "${IOJ_GAME_COOK_ROOT}" "${IOJ_GAME_STAGE_ROOT}")
  set(stage_arguments -skipcook -stage -NoBootstrapExe ${container_arguments})
  set(stage_targets stage)
  # Read the existing files without adding a CMake dependency on compiling the player.
  set(player_file "$<TARGET_FILE_DIR:IojPlayer>/$<TARGET_FILE_NAME:IojPlayer>")

  if(UE_CONFIGURATION STREQUAL "Development")
    add_custom_target(check-refresh-binaries
      COMMAND "${CMAKE_COMMAND}"
        "-Deditor=${UE_DEVELOPMENT_EDITOR_CMD_EXE}"
        "-Deditor_module=${IOJ_UNREAL_PROJECT_DIR}/Binaries/${UE_PLATFORM}/UnrealEditor-SandboxEditor.dll"
        "-Dplayer=${player_file}"
        "-Dgame=${IOJ_UNREAL_PROJECT_DIR}/Binaries/${UE_PLATFORM}/${IOJ_GAME_DLL_NAME}"
        -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_refresh_binaries.cmake"
      VERBATIM
    )
    add_unreal_build_cook_run_target(cook-saved-assets
      COMMENT "Cooking saved assets"
      ARGUMENTS ${cook_arguments} -iterate -skipbuildeditor
    )
    add_dependencies(cook-saved-assets check-refresh-binaries)

    add_unreal_build_cook_run_target(refresh-game-assets
      COMMENT "Staging for Play Mission"
      ARGUMENTS ${stage_arguments} -skipbuildeditor
    )
    add_dependencies(refresh-game-assets cook-saved-assets)
    list(APPEND stage_targets refresh-game-assets)
  endif()

  add_unreal_build_cook_run_target(stage
    SHIPPING_OUTPUT "${IOJ_GAME_STAGE_DIRECTORY}"
    COMMENT "Staging Sandbox ${UE_PLATFORM} ${UE_CONFIGURATION}"
    ARGUMENTS ${stage_arguments}
  )

  add_dependencies(stage IojPlayer)
  cmake_path(GET IOJ_GAME_STAGE_EXECUTABLE PARENT_PATH staged_host_directory)
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/IojPlayer.path"
    CONTENT "${IOJ_GAME_STAGE_EXECUTABLE}\n")
  foreach(stage_target IN LISTS stage_targets)
    add_custom_command(TARGET ${stage_target} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${player_file}" "${staged_host_directory}/"
      COMMAND "${CMAKE_COMMAND}" -E compare_files
        "$<TARGET_FILE_DIR:ioj::unreal_game>/$<TARGET_FILE_NAME:ioj::unreal_game>" "${staged_host_directory}/${IOJ_GAME_DLL_NAME}"
      COMMAND "${CMAKE_COMMAND}"
        "-Druntime_dlls=$<TARGET_RUNTIME_DLLS:IojPlayer>"
        "-Ddestination=${staged_host_directory}"
        -P "${PROJECT_SOURCE_DIR}/cmake/stage_runtime_dependencies.cmake"
      VERBATIM
    )
    if(UE_CONFIGURATION STREQUAL "Development")
      add_custom_command(TARGET ${stage_target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${IOJ_UNREAL_PROJECT_DIR}/Saved"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${CMAKE_CURRENT_BINARY_DIR}/IojPlayer.path" "${IOJ_UNREAL_PROJECT_DIR}/Saved/IojPlayer.path"
        VERBATIM
      )
    endif()
  endforeach()

  if(IOJ_SHIPPING_BENCHMARK)
    return()
  endif()

  add_unreal_build_cook_run_target(archive
    SHIPPING_OUTPUT "${IOJ_GAME_ARCHIVE_DIRECTORY}"
    COMMENT "Archiving Sandbox ${UE_PLATFORM} ${UE_CONFIGURATION}"
    ARGUMENTS
      -skipcook
      -skipstage
      -NoBootstrapExe
      -archive
      ${container_arguments}
      "-archivedirectory=${IOJ_GAME_ARCHIVE_ROOT}"
  )

  # Non-Shipping archives are updated in place and may contain the older stock launcher.
  if(NOT UE_CONFIGURATION STREQUAL "Shipping")
    cmake_path(REPLACE_EXTENSION IOJ_GAME_DLL_NAME ".exe" OUTPUT_VARIABLE stock_game_executable)
    add_custom_command(TARGET archive POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E rm -f "${IOJ_GAME_ARCHIVE_DIRECTORY}/Sandbox.exe"
        "${IOJ_GAME_ARCHIVE_DIRECTORY}/Sandbox/Binaries/Win64/${stock_game_executable}"
      VERBATIM
    )
  endif()

  set(verify_script "${CMAKE_CURRENT_BINARY_DIR}/verify-package.cmake")
  configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/verify_package.cmake.in" "${verify_script}.in" @ONLY)
  file(GENERATE OUTPUT "${verify_script}" INPUT "${verify_script}.in")
  add_custom_target(verify-package
    COMMAND "${CMAKE_COMMAND}" -P "${verify_script}"
    DEPENDS game-package-tools-host
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "Verifying archived Sandbox ${UE_PLATFORM} ${UE_CONFIGURATION}"
    USES_TERMINAL
    VERBATIM
  )
  if(UE_CONFIGURATION STREQUAL "Shipping")
    include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/shipping_installer.cmake")
  endif()
endfunction()
