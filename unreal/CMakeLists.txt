if(NOT IOJ_WITH_UNREAL)
  return()
endif()

if(NOT CMAKE_HOST_WIN32)
  message(FATAL_ERROR
    "This initial CMake build layer supports Windows hosts only. "
    "It invokes Unreal's Engine/Build/BatchFiles build scripts.")
endif()

if(NOT UE_ROOT)
  message(FATAL_ERROR
    "UE_ROOT is required. Set the UE_ROOT environment variable, pass "
    "-DUE_ROOT=<engine-root>, or set UE_ROOT in CMakeUserPresets.json.")
endif()

cmake_path(ABSOLUTE_PATH UE_ROOT BASE_DIRECTORY "${PROJECT_SOURCE_DIR}" NORMALIZE
  OUTPUT_VARIABLE UE_ROOT_ABSOLUTE)
set(engine_build_dir "${UE_ROOT_ABSOLUTE}/Engine/Build")
set(engine_bin "${UE_ROOT_ABSOLUTE}/Engine/Binaries/Win64")
set(UE_BUILD_SCRIPT "${engine_build_dir}/BatchFiles/RunUBT.bat")
set(UE_RUN_UAT_SCRIPT "${engine_build_dir}/BatchFiles/RunUAT.bat")
set(UE_UNREAL_PAK_EXE "${engine_bin}/UnrealPak.exe")

if(EXISTS "${engine_build_dir}/InstalledBuild.txt" OR NOT EXISTS "${UE_BUILD_SCRIPT}")
  message(FATAL_ERROR
    "UE_ROOT='${UE_ROOT_ABSOLUTE}' must point to the patched UE 5.8.4 source build. "
    "The game DLL requires a unique UBT build environment.")
endif()

file(READ "${engine_build_dir}/Build.version" engine_build)
foreach(component IN ITEMS MajorVersion MinorVersion PatchVersion)
  string(JSON ${component} GET "${engine_build}" ${component})
endforeach()
if(NOT "${MajorVersion}.${MinorVersion}.${PatchVersion}" STREQUAL "5.8.4")
  message(FATAL_ERROR "Sandbox requires the patched Unreal Engine 5.8.4 source tree. UE_ROOT='${UE_ROOT_ABSOLUTE}' contains ${MajorVersion}.${MinorVersion}.${PatchVersion}.")
endif()

foreach(tool IN ITEMS "${UE_RUN_UAT_SCRIPT}" "${UE_UNREAL_PAK_EXE}")
  if(NOT EXISTS "${tool}")
    message(FATAL_ERROR "UE_ROOT='${UE_ROOT_ABSOLUTE}' is missing '${tool}'.")
  endif()
endforeach()

# A source-engine editor executable is an output of the editor build.
set(editor_name UnrealEditor)
if(UE_CONFIGURATION MATCHES "^(Debug|DebugGame)$")
  string(APPEND editor_name "-Win64-${UE_CONFIGURATION}")
endif()
set(UE_EDITOR_EXE "${engine_bin}/${editor_name}.exe")
set(UE_EDITOR_CMD_EXE "${engine_bin}/${editor_name}-Cmd.exe")
set(IOJ_UPROJECT "${IOJ_UNREAL_PROJECT_DIR}/Sandbox.uproject")

set(artifact_root "$ENV{IOJ_GAME_ARTIFACT_ROOT}")
if(artifact_root STREQUAL "")
  set(artifact_root "${PROJECT_SOURCE_DIR}/out/game-package")
endif()
set(IOJ_GAME_ARTIFACT_ROOT "${artifact_root}" CACHE PATH
  "Root directory for cooked, staged, and archived game artifacts")
cmake_path(ABSOLUTE_PATH IOJ_GAME_ARTIFACT_ROOT BASE_DIRECTORY "${PROJECT_SOURCE_DIR}" NORMALIZE
  OUTPUT_VARIABLE artifact_root)
set(platform_root "${artifact_root}/${UE_PLATFORM}")
if(IOJ_SHIPPING_BENCHMARKING)
  set(IOJ_GAME_TARGET SandboxBenchmarking)
  set(IOJ_GAME_CONFIGURATION_ROOT "${platform_root}/ShippingBenchmarking")
else()
  set(IOJ_GAME_TARGET Sandbox)
  set(IOJ_GAME_CONFIGURATION_ROOT "${platform_root}/${UE_CONFIGURATION}")
endif()
set(IOJ_GAME_COOK_ROOT "${platform_root}/cook")
set(IOJ_GAME_STAGE_ROOT "${IOJ_GAME_CONFIGURATION_ROOT}/stage")
set(IOJ_GAME_STAGE_DIRECTORY "${IOJ_GAME_STAGE_ROOT}/Windows")
set(IOJ_GAME_STAGE_EXECUTABLE "${IOJ_GAME_STAGE_DIRECTORY}/Sandbox/Binaries/Win64/ioj.exe")
set(IOJ_GAME_ARCHIVE_DIRECTORY "${IOJ_GAME_CONFIGURATION_ROOT}/archive")
set(IOJ_GAME_VERIFICATION_ROOT "${IOJ_GAME_CONFIGURATION_ROOT}/verification")

sandbox_add_rust_host_tool(
  game-package-tools
  IOJ_GAME_PACKAGE_TOOLS
)
configure_file("${PROJECT_SOURCE_DIR}/cmake/unreal-paths.json.in"
  "${PROJECT_BINARY_DIR}/unreal-paths.json" @ONLY)

include("${PROJECT_SOURCE_DIR}/cmake/unreal.cmake")
include("${PROJECT_SOURCE_DIR}/cmake/unreal_packaging.cmake")

add_subdirectory(cmake)

foreach(target IN ITEMS launch-editor debug-editor)
  set(launch_args "-ini:EditorPerProjectUserSettings:[/Script/LiveCoding.LiveCodingSettings]:bEnabled=False")
  if(target STREQUAL "debug-editor")
    list(APPEND launch_args -WaitForDebugger)
  endif()
  add_custom_target(${target}
    COMMAND "${UE_EDITOR_EXE}" "${IOJ_UPROJECT}" ${launch_args}
    DEPENDS editor
    USES_TERMINAL
    VERBATIM
  )
endforeach()

set(IOJ_UNIT_AUTOMATION_FILTERS
  SandboxEditor.Authoring
  Sandbox.UnitTests
  Sandbox.EditorTests
  SandboxEditor.UnitTests
  SandboxShaders.UnitTests
  SandboxCoreEngine.UnitTests
  SandboxISMC.UnitTests
)
set(IOJ_LEVEL_AUTOMATION_FILTERS
  SandboxCoreEngine.LevelTests
)

add_unreal_automation_test(
  Sandbox.UnitTests
  FILTERS ${IOJ_UNIT_AUTOMATION_FILTERS}
  LABELS unit
)
add_unreal_automation_test(
  Sandbox.S7AuthoringTests
  FILTERS
    Sandbox.UnitTests.S7LevelAuthoring
  LABELS s7-authoring
)
add_unreal_automation_test(
  Sandbox.S7PlayableTests
  FILTERS Sandbox.UnitTests.S7PlayableLevel
  LABELS s7-authoring
)
if(UE_CONFIGURATION STREQUAL "Development")
  add_unreal_automation_test(
    Sandbox.StagedEditorLevelTests
    FILTERS Sandbox.StagedEditorTests
    LABELS staged-editor
  )
  set_tests_properties(Sandbox.StagedEditorLevelTests PROPERTIES
    ENVIRONMENT "IOJ_GAME_ARTIFACT_ROOT=${artifact_root}"
  )
endif()
add_unreal_automation_test(
  SandboxISMC.ModuleLoadSmoke
  FILTERS SandboxISMC.ModuleLoadSmoke
  LABELS ismc-module-smoke
)
add_unreal_automation_test(
  SandboxISMC.UnitTests
  FILTERS SandboxISMC.UnitTests
  LABELS ismc
)
add_unreal_automation_test(
  Sandbox.LevelTests
  FILTERS ${IOJ_LEVEL_AUTOMATION_FILTERS}
  LABELS level
)
add_unreal_automation_test(
  Sandbox.AllAutomationTests
  FILTERS
    ${IOJ_UNIT_AUTOMATION_FILTERS}
    ${IOJ_LEVEL_AUTOMATION_FILTERS}
  LABELS all
)
add_unreal_automation_test(
  USFLoader.UnitTests
  FILTERS USFLoader.UnitTests
  LABELS usfloader
)

sandbox_make_automation_exec_commands(ismc_render_test_commands
  "StartsWith:SandboxISMC.RenderTests")
add_unreal_editor_test(SandboxISMC.RenderTests
  ARGUMENTS
    "${ismc_render_test_commands}"
    -RenderOffscreen
  LABELS level all
  TIMEOUT 900
)

add_custom_target(unreal-unit-tests
  DEPENDS
    editor
    ioj-tests
)
set_property(TARGET unreal-unit-tests PROPERTY FOLDER "Sandbox/Unreal/Tests")

sandbox_project_enables_plugin(experiments_enabled "${IOJ_UPROJECT}" SandboxExperiments)
option(IOJ_ENABLE_COLD_SHADER_TESTS "Register explicit fresh shader compilation tests" OFF)
if(experiments_enabled)
  sandbox_make_automation_exec_commands(material_compilation_test_commands
    "StartsWith:SandboxShaders.MaterialCompilation")
  add_unreal_editor_test(SandboxShaders.MaterialCompilation
    ARGUMENTS
      "${material_compilation_test_commands}"
      -AllowCommandletRendering
    LABELS focused-material all
    TIMEOUT 900
  )
  if(IOJ_ENABLE_COLD_SHADER_TESTS)
    add_unreal_editor_test(SandboxShaders.MaterialCompilation.Cold
      ARGUMENTS
        "${material_compilation_test_commands}"
        -AllowCommandletRendering
        -SandboxFreshShaderCompilation
        "-ini:Engine:[SystemSettings]:r.ShaderCompiler.JobCacheDDC=0,[SystemSettings]:r.ShaderCompiler.DebugDiscardCacheOutputs=1"
      LABELS cold-compilation
      TIMEOUT 900
    )
  endif()
endif()

sandbox_make_automation_exec_commands(included_function_compilation_test_commands
  "StartsWith:USFLoader.IncludedFunctionCompilation")
add_unreal_editor_test(USFLoader.IncludedFunctionCompilation
  ARGUMENTS
    "${included_function_compilation_test_commands}"
    -AllowCommandletRendering
  LABELS usfloader
  TIMEOUT 900
)
if(IOJ_ENABLE_COLD_SHADER_TESTS)
  add_unreal_editor_test(USFLoader.IncludedFunctionCompilation.Cold
    ARGUMENTS
      "${included_function_compilation_test_commands}"
      -AllowCommandletRendering
      -SandboxFreshShaderCompilation
      "-ini:Engine:[SystemSettings]:r.ShaderCompiler.JobCacheDDC=0,[SystemSettings]:r.ShaderCompiler.DebugDiscardCacheOutputs=1"
    LABELS cold-compilation
    TIMEOUT 900
  )
endif()

set(all_editor_automation_filters
  ${IOJ_UNIT_AUTOMATION_FILTERS}
  ${IOJ_LEVEL_AUTOMATION_FILTERS}
  SandboxISMC.ModuleLoadSmoke
  SandboxISMC.RenderTests
  USFLoader.UnitTests
  USFLoader.IncludedFunctionCompilation
)
if(experiments_enabled)
  list(APPEND all_editor_automation_filters SandboxShaders.MaterialCompilation)
endif()
sandbox_make_automation_filter_expression(all_editor_automation_expression
  ${all_editor_automation_filters})
sandbox_make_automation_exec_commands(all_editor_automation_commands
  "${all_editor_automation_expression}")
add_unreal_editor_test(Sandbox.AllEditorTests
  ARGUMENTS
    "${all_editor_automation_commands}"
    -RenderOffscreen
    -AllowCommandletRendering
  LABELS unreal-all
  TIMEOUT 1800
)
