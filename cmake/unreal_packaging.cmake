include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/validate_arguments.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/unreal_arguments.cmake")

function(add_unreal_build_cook_run_target target_name)
  cmake_parse_arguments(PARSE_ARGV 1 uat "" "COMMENT;SHIPPING_OUTPUT" "ARGUMENTS;PRE_COMMAND")

  ioj_validate_arguments(uat "add_unreal_build_cook_run_target(${target_name})" COMMENT)

  set(clean_output)
  if(UE_CONFIGURATION STREQUAL "Shipping" AND uat_SHIPPING_OUTPUT)
    set(clean_output COMMAND "${CMAKE_COMMAND}"
      "-Dconfiguration_root=${IOJ_GAME_CONFIGURATION_ROOT}"
      "-Doutput=${uat_SHIPPING_OUTPUT}"
      -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/clean_shipping_output.cmake")
  endif()

  add_custom_target(${target_name}
    ${uat_PRE_COMMAND}
    ${clean_output}
    COMMAND
      "${CMAKE_COMMAND}" -E env
      "IOJ_NATIVE_TOOLCHAIN=${IOJ_NATIVE_TOOLCHAIN}"
      cmd.exe /d /c call "${UE_RUN_UAT_SCRIPT}" BuildCookRun
      "-project=${IOJ_UPROJECT}"
      "-target=${IOJ_GAME_TARGET}"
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
  endif()

  sandbox_make_unreal_container_arguments(container_arguments
    "${IOJ_GAME_COOK_ROOT}" "${IOJ_GAME_STAGE_ROOT}")

  cmake_path(GET IOJ_GAME_STAGE_EXECUTABLE PARENT_PATH staged_host_directory)
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/IojPlayer.path"
    CONTENT "${IOJ_GAME_STAGE_EXECUTABLE}\n")
  # Resolve binary paths outside the staging commands so only the standalone stage builds the player.
  set(stage_script "${CMAKE_CURRENT_BINARY_DIR}/stage-player.cmake")
  configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/stage_player.cmake.in" "${stage_script}.in" @ONLY)
  file(GENERATE OUTPUT "${stage_script}" INPUT "${stage_script}.in")

  set(stage_targets stage)
  if(UE_CONFIGURATION STREQUAL "Development")
    list(APPEND stage_targets stage-existing)
  endif()

  foreach(stage_target IN LISTS stage_targets)
    set(pre_command)
    if(stage_target STREQUAL "stage-existing")
      set(pre_command COMMAND "${CMAKE_COMMAND}" -Dcheck_inputs=ON -P "${stage_script}")
    endif()
    add_unreal_build_cook_run_target(${stage_target}
      SHIPPING_OUTPUT "${IOJ_GAME_STAGE_DIRECTORY}"
      COMMENT "Staging Sandbox ${UE_PLATFORM} ${UE_CONFIGURATION}"
      PRE_COMMAND ${pre_command}
      ARGUMENTS -skipcook -stage -NoBootstrapExe ${container_arguments}
    )
    add_custom_command(TARGET ${stage_target} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -P "${stage_script}"
      VERBATIM
    )
  endforeach()
  add_dependencies(stage IojPlayer)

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
  if(UE_CONFIGURATION STREQUAL "Shipping" AND NOT IOJ_SHIPPING_BENCHMARKING)
    include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/shipping_installer.cmake")
  endif()
endfunction()
