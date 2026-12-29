include("${CMAKE_CURRENT_LIST_DIR}/validate_arguments.cmake")

# >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
# Cache variables
# <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<

option(IOJ_ENABLE_UBA_CACHE "Start and use the local Unreal Build Accelerator cache" ON)
set(IOJ_UBA_CACHE_CAPACITY_GB 500 CACHE STRING "Local UBA cache capacity in GB")
set(UE_ROOT "$ENV{UE_ROOT}" CACHE PATH "Root directory of the Unreal Engine installation")
set(UE_PLATFORM Win64 CACHE STRING "Unreal target platform passed to UnrealBuildTool")
set(UE_CONFIGURATION Development CACHE STRING "Unreal target configuration and ioj artifact configuration")
set_property(CACHE UE_CONFIGURATION PROPERTY STRINGS Debug DebugGame Development Shipping Test)

# >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
# Build
# <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<

function(add_unreal_target target_name unreal_target)
  cmake_parse_arguments(PARSE_ARGV 2 build "" "" "BYPRODUCTS")
  set(build_command coj unreal-build)
  if(IOJ_ENABLE_UBA_CACHE)
    set(build_command
      pwsh -NoProfile -File "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/build_with_uba_cache.ps1"
        -EngineRoot "${UE_ROOT_ABSOLUTE}"
        -CapacityGB "${IOJ_UBA_CACHE_CAPACITY_GB}"
    )
  endif()

  add_custom_target(${target_name}
    BYPRODUCTS ${build_BYPRODUCTS}
    COMMAND
      ${build_command}
      --build-script "${UE_BUILD_SCRIPT}"
      --target ${unreal_target}
      --platform ${UE_PLATFORM}
      --configuration ${UE_CONFIGURATION}
      --project "${IOJ_UPROJECT}"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "Building ${unreal_target} ${UE_PLATFORM} ${UE_CONFIGURATION} through UnrealBuildTool"
    USES_TERMINAL
    VERBATIM
  )
endfunction()

# >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
# Automation
# <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<

function(sandbox_project_enables_plugin output project_file plugin_name)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${project_file}")
  file(READ "${project_file}" project_json)
  string(JSON plugin_count LENGTH "${project_json}" Plugins)
  set(enabled OFF)
  if(plugin_count GREATER 0)
    math(EXPR last_plugin "${plugin_count} - 1")
    foreach(index RANGE 0 ${last_plugin})
      string(JSON name GET "${project_json}" Plugins ${index} Name)
      if(name STREQUAL plugin_name)
        string(JSON enabled GET "${project_json}" Plugins ${index} Enabled)
        break()
      endif()
    endforeach()
  endif()
  set(${output} "${enabled}" PARENT_SCOPE)
endfunction()

function(sandbox_make_automation_exec_commands output)
  list(TRANSFORM ARGN PREPEND "StartsWith:")
  list(JOIN ARGN "+" filters)
  # Keep Unreal's startup discovery delay so editor session discovery cannot reset an active run.
  set(${output} "-ExecCmds=Automation RunTests ${filters}; Quit" PARENT_SCOPE)
endfunction()

function(add_unreal_editor_test test_name)
  cmake_parse_arguments(PARSE_ARGV 1 editor_test "" "TIMEOUT" "ARGUMENTS;LABELS")

  ioj_validate_arguments(editor_test "add_unreal_editor_test(${test_name})" ARGUMENTS LABELS TIMEOUT)

  add_test(
    NAME "${test_name}"
    COMMAND "${UE_EDITOR_CMD_EXE}" "${IOJ_UPROJECT}"
      ${editor_test_ARGUMENTS}
      -unattended -nop4 -nosplash -nosound -stdout
  )

  set_tests_properties("${test_name}" PROPERTIES
    FAIL_REGULAR_EXPRESSION "Found 0 automation tests based on;Test Completed\\. Result=\\{Fail\\};Test Completed\\. Result=\\{Error\\};TEST COMPLETE\\. EXIT CODE: -?[1-9][0-9]*"
    PASS_REGULAR_EXPRESSION "TEST COMPLETE\\. EXIT CODE: 0"
    LABELS "${editor_test_LABELS}"
    TIMEOUT "${editor_test_TIMEOUT}"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  )
endfunction()

function(add_unreal_automation_test test_name)
  cmake_parse_arguments(PARSE_ARGV 1 automation_test "" "" "FILTERS;LABELS")

  ioj_validate_arguments(automation_test "add_unreal_automation_test(${test_name})" FILTERS LABELS)

  sandbox_make_automation_exec_commands(automation_exec_commands ${automation_test_FILTERS})
  add_unreal_editor_test("${test_name}"
    ARGUMENTS
      "${automation_exec_commands}"
      -nullrhi
    LABELS ${automation_test_LABELS}
    TIMEOUT 900
  )
endfunction()

# >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
# Packaging
# <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<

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

  if(UE_CONFIGURATION STREQUAL "Development")
    set(cook_arguments
      -cook
      -skipstage
      "-unrealexe=${UE_EDITOR_CMD_EXE}"
      "-cookoutputdir=${IOJ_GAME_COOK_ROOT}/Windows"
    )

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

  set(container_arguments
    -pak
    -iostore
    -compressed
    -prereqs
    "-cookoutputdir=${IOJ_GAME_COOK_ROOT}"
    "-stagingdirectory=${IOJ_GAME_STAGE_ROOT}"
  )

  cmake_path(GET IOJ_GAME_STAGE_EXECUTABLE PARENT_PATH staged_host_directory)
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/IojGame.path"
    CONTENT "${IOJ_GAME_STAGE_EXECUTABLE}\n")
  # Resolve binary paths outside the staging commands so only the standalone stage builds the app.
  set(stage_script "${CMAKE_CURRENT_BINARY_DIR}/stage-game.cmake")
  configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/stage_game.cmake.in" "${stage_script}.in" @ONLY)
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
  add_dependencies(stage ioj-game)

  add_unreal_build_cook_run_target(archive
    SHIPPING_OUTPUT "${IOJ_GAME_ARCHIVE_DIRECTORY}"
    COMMENT "Archiving Sandbox ${UE_PLATFORM} ${UE_CONFIGURATION}"
    ARGUMENTS
      -skipcook
      -skipstage
      -NoBootstrapExe
      -archive
      ${container_arguments}
      "-archivedirectory=${IOJ_GAME_ARCHIVE_DIRECTORY}"
  )

  # Non-Shipping archives are updated in place and may contain the older stock launcher.
  if(NOT UE_CONFIGURATION STREQUAL "Shipping")
    add_custom_command(TARGET archive POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E rm -f "${IOJ_GAME_ARCHIVE_DIRECTORY}/Sandbox.exe"
        "${IOJ_GAME_ARCHIVE_DIRECTORY}/Sandbox/Binaries/Win64/${game_binary_name}.exe"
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
