function(sandbox_assert_equal test_name actual expected)
  if(NOT "${actual}" STREQUAL "${expected}")
    message(FATAL_ERROR
      "${test_name} failed: expected '${expected}', got '${actual}'.")
  endif()
endfunction()
