add_executable(material-gen-tests)
target_sources(material-gen-tests PRIVATE material_tests.cpp)
target_link_libraries(material-gen-tests PRIVATE
  material-gen
  lispb-target-compiler
  GTest::gtest_main
  sandbox::native_defaults
)
ioj_enable_warnings(material-gen-tests CODEGEN)

add_test(NAME MaterialGenTests COMMAND material-gen-tests
  WORKING_DIRECTORY "${IOJ_UNREAL_PROJECT_DIR}"
)
set_tests_properties(MaterialGenTests PROPERTIES LABELS "unit;all;native;codegen")
