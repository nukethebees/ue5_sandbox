function(expect_rejection diagnostic)
  execute_process(
    COMMAND "${EXECUTABLE}" ${ARGN}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
  )
  string(FIND "${output}${error}" "${diagnostic}" diagnostic_position)
  if(NOT result STREQUAL "2" OR diagnostic_position EQUAL -1)
    message(FATAL_ERROR
      "Expected rejection '${diagnostic}', got exit ${result}:\n${output}${error}"
    )
  endif()
endfunction()

set(valid_arguments "${PROJECT_FILE}" --compile sandbox-code)
expect_rejection("Expected a manifest, action and module name" ${valid_arguments} --unknown value)
expect_rejection("Cannot open LispB source:" missing-project.lispb --compile sandbox-code)
