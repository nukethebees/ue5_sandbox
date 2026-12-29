if(IOJ_POLICY)
  set(policy_test_option --policy)
endif()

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
