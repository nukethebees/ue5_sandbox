include("${CMAKE_CURRENT_LIST_DIR}/assertions.cmake")

if(IOJ_POLICY)
  set(policy_test_option --policy)
endif()

if(WIN32 AND IOJ_IS_CLANG_CL)
  add_test(NAME CMake.CompilerCache
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/cmake/tests/test_compiler_cache.py"
      --source-dir "${PROJECT_SOURCE_DIR}"
      --cmake "${CMAKE_COMMAND}"
      --compiler "${CMAKE_CXX_COMPILER}"
      --msvc-compiler "${msvc_cl}"
      --archiver "${CMAKE_AR}"
      ${policy_test_option}
  )
  set_tests_properties(CMake.CompilerCache PROPERTIES
    LABELS "integration;subprocess;all;cmake;compiler-cache"
    TIMEOUT 120
  )
endif()

add_subdirectory(msvc_environment)

set(plugin_fixture "${CMAKE_CURRENT_BINARY_DIR}/plugins.uproject")
file(WRITE "${plugin_fixture}" [=[{"Plugins":[
  {"Name":"EnabledPlugin","Enabled":true},
  {"Name":"SandboxExperiments","Enabled":false}
]}]=])
sandbox_project_enables_plugin(plugin_enabled "${plugin_fixture}" EnabledPlugin)
sandbox_assert_equal("explicitly enabled plugin" "${plugin_enabled}" ON)
sandbox_project_enables_plugin(plugin_enabled "${plugin_fixture}" SandboxExperiments)
sandbox_assert_equal("explicitly disabled plugin" "${plugin_enabled}" OFF)
sandbox_project_enables_plugin(plugin_enabled "${plugin_fixture}" MissingPlugin)
sandbox_assert_equal("absent opt-in plugin" "${plugin_enabled}" OFF)

add_test(NAME CMake.Presets
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/cmake/presets/generate.py" --check
)
set_tests_properties(CMake.Presets PROPERTIES
  LABELS "unit;all;cmake"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
)

add_test(NAME CMake.IojWorkflow
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/cmake/presets/test_ioj_workflow.py"
    --source-dir "${PROJECT_SOURCE_DIR}"
    --cmake "${CMAKE_COMMAND}"
    "--llvm-root=${LLVM_ROOT}"
    ${policy_test_option}
)
set_tests_properties(CMake.IojWorkflow PROPERTIES
  LABELS "integration;subprocess;all;cmake"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
)

add_test(NAME CMake.RustHostTools
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/cmake/tests/test_rust_host_tools.py"
    --source-dir "${PROJECT_SOURCE_DIR}"
    --cmake "${CMAKE_COMMAND}"
)
set_tests_properties(CMake.RustHostTools PROPERTIES
  LABELS "integration;subprocess;cmake"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
)
