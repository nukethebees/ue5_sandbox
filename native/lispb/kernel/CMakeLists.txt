add_library(kernel-codegen-lib
  src/document.cpp
  src/expressions.cpp
  src/compiler.cpp
  src/lowering.cpp
  src/parser.cpp
  src/reference_evaluator.cpp
  src/renderer.cpp
  src/module_lowering.cpp
  src/test_renderer.cpp
  src/validation.cpp
)
set_target_properties(kernel-codegen-lib PROPERTIES UNITY_BUILD OFF)
target_include_directories(kernel-codegen-lib PUBLIC include)
target_link_libraries(kernel-codegen-lib
  PUBLIC
    sandbox::native_defaults
    lispb-output
    lispb-syntax
    native-core-headers
  PRIVATE
    codegen-lib
    ioj::codegen_pch
)
ioj_enable_warnings(kernel-codegen-lib CODEGEN)

add_executable(kernel-codegen-tests
  tests/compiler_io_tests.cpp
  tests/compiler_tests.cpp
)
set_target_properties(kernel-codegen-tests PROPERTIES UNITY_BUILD OFF)
target_include_directories(kernel-codegen-tests PRIVATE src)
target_link_libraries(kernel-codegen-tests PRIVATE
  codegen-lib
  kernel-codegen-lib
  lispb-syntax
  GTest::gtest_main
  sandbox::native_defaults
  ioj::test_pch
  ioj::codegen_pch
)
ioj_enable_warnings(kernel-codegen-tests CODEGEN)

add_test(NAME kernel-codegen-tests COMMAND kernel-codegen-tests)
set_tests_properties(kernel-codegen-tests PROPERTIES LABELS "unit;all;native;codegen")

set(KERNEL_STANDARD_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/standard-generated")
set(KERNEL_STANDARD_FILES
  "${KERNEL_STANDARD_OUTPUT}/arithmetic.h"
  "${KERNEL_STANDARD_OUTPUT}/arithmetic.cpp"
  "${KERNEL_STANDARD_OUTPUT}/arithmetic_tests.cpp"
  "${KERNEL_STANDARD_OUTPUT}/components.h"
  "${KERNEL_STANDARD_OUTPUT}/components.cpp"
)
add_custom_command(
  OUTPUT ${KERNEL_STANDARD_FILES}
  COMMAND "$<TARGET_FILE:lispb-executable>" "${PROJECT_SOURCE_DIR}/lispb/project.lispb" --compile kernel-standard
    --build-root "${CMAKE_BINARY_DIR}"
    --depfile "${CMAKE_CURRENT_BINARY_DIR}/kernel-standard.d"
  DEPFILE "${CMAKE_CURRENT_BINARY_DIR}/kernel-standard.d"
  DEPENDS
    lispb-executable
    "${PROJECT_SOURCE_DIR}/lispb/project.lispb"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/kernels.lispb"
  COMMENT "Generating standard C++ kernel tests"
  VERBATIM
)
add_executable(kernel-generated-standard-tests
  tests/standard_anchor_tests.cpp
  ${KERNEL_STANDARD_FILES}
)
set_target_properties(kernel-generated-standard-tests PROPERTIES UNITY_BUILD OFF)
target_include_directories(kernel-generated-standard-tests PRIVATE
  "${KERNEL_STANDARD_OUTPUT}"
)
target_link_libraries(kernel-generated-standard-tests
  PRIVATE
    GTest::gtest_main
    sandbox::native_defaults
    ioj::test_pch
)
ioj_enable_warnings(kernel-generated-standard-tests CODEGEN)
add_test(NAME kernel-generated-standard-tests COMMAND kernel-generated-standard-tests)
set_tests_properties(kernel-generated-standard-tests PROPERTIES LABELS "unit;all;native;codegen")
add_dependencies(kernel-codegen-tests kernel-generated-standard-tests)
