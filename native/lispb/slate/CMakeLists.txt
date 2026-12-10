add_library(slate-codegen-lib
  src/document.cpp
  src/compiler.cpp
  src/parser.cpp
  src/renderer.cpp
)
target_include_directories(slate-codegen-lib PUBLIC include)
target_link_libraries(slate-codegen-lib
  PUBLIC
    sandbox::native_defaults
    lispb-output
    lispb-syntax
    codegen-lib
  PRIVATE
    ioj::codegen_pch
)
ioj_enable_warnings(slate-codegen-lib CODEGEN)

add_executable(slate-codegen-tests
  tests/compiler_io_tests.cpp
  tests/compiler_tests.cpp
)
target_include_directories(slate-codegen-tests PRIVATE src)
target_link_libraries(slate-codegen-tests PRIVATE
  slate-codegen-lib
  lispb-syntax
  GTest::gtest_main
  sandbox::native_defaults
  ioj::test_pch
  ioj::codegen_pch
)
ioj_enable_warnings(slate-codegen-tests CODEGEN)

add_test(NAME slate-codegen-tests COMMAND slate-codegen-tests)
set_tests_properties(slate-codegen-tests PROPERTIES LABELS "unit;all;native;codegen")

set(SLATE_COMPILE_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/tests/compile")
set(SLATE_COMPILE_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/compile-generated")
set(SLATE_COMPILE_HEADERS
  "${SLATE_COMPILE_OUTPUT}/CompileSmoke/Widgets.slate.generated.h"
  "${SLATE_COMPILE_OUTPUT}/CompileSmoke/Host.slate.generated.h"
)
add_custom_command(
  OUTPUT ${SLATE_COMPILE_HEADERS}
  COMMAND "$<TARGET_FILE:lispb-executable>" "${PROJECT_SOURCE_DIR}/lispb/project.lispb" --compile slate-compile-fixture
    --build-root "${CMAKE_BINARY_DIR}"
    --depfile "${CMAKE_CURRENT_BINARY_DIR}/slate-compile-fixture.d"
  DEPFILE "${CMAKE_CURRENT_BINARY_DIR}/slate-compile-fixture.d"
  DEPENDS lispb-executable
    "${PROJECT_SOURCE_DIR}/lispb/project.lispb"
    "${SLATE_COMPILE_FIXTURE}/widgets.lispb"
  VERBATIM
)
add_executable(slate-generated-compile-tests
  tests/compile/main.cpp
  tests/compile/other.cpp
  ${SLATE_COMPILE_HEADERS}
)
set_target_properties(slate-generated-compile-tests PROPERTIES UNITY_BUILD OFF)
target_include_directories(slate-generated-compile-tests PRIVATE "${SLATE_COMPILE_OUTPUT}")
target_link_libraries(slate-generated-compile-tests PRIVATE sandbox::native_defaults)
ioj_enable_warnings(slate-generated-compile-tests CODEGEN)
add_dependencies(slate-codegen-tests slate-generated-compile-tests)
add_test(NAME SlateGeneratedCompileSmoke COMMAND slate-generated-compile-tests)
set_tests_properties(SlateGeneratedCompileSmoke PROPERTIES LABELS "unit;all;native;codegen")

add_test(NAME SlateExpandCli
  COMMAND "${CMAKE_COMMAND}"
    "-DSLATEC=$<TARGET_FILE:lispb-executable>"
    "-DFIXTURE=${SLATE_COMPILE_FIXTURE}"
    "-DPROJECT_FILE=${PROJECT_SOURCE_DIR}/lispb/project.lispb"
    "-DBUILD_ROOT=${CMAKE_BINARY_DIR}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expand_cli.cmake"
)
set_tests_properties(SlateExpandCli PROPERTIES LABELS "unit;all;native;codegen")

lispb_add_manifest_target(generate-slate-code compile
  slate-core-widgets slate-ui-showcase slate-heatmap-benchmark slate-experiment-widgets slate-radar slate-heatmap-rdg slate-scatter slate-smoke slate-volume-heatmap slate-level-select
)
lispb_add_manifest_target(check-generated-slate-code check
  slate-core-widgets slate-ui-showcase slate-heatmap-benchmark slate-experiment-widgets slate-radar slate-heatmap-rdg slate-scatter slate-smoke slate-volume-heatmap slate-level-select
)
