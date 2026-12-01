if(IOJ_NATIVE_POLICY_AVAILABLE)
  add_test(
    NAME NativePolicy.Compiler
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/llvm/policy/tests/run.py"
      --compiler "${CMAKE_CXX_COMPILER}"
  )
  set_tests_properties(NativePolicy.Compiler PROPERTIES LABELS "native-policy")
endif()

if(NOT IOJ_ENABLE_CLANG_TIDY)
  return()
endif()

if(NOT IOJ_IS_CLANG_CL)
  message(FATAL_ERROR "IOJ_ENABLE_CLANG_TIDY requires the clang-cl toolchain.")
endif()

ioj_find_llvm_tool(IOJ_CLANG_TIDY_EXECUTABLE clang-tidy)
add_test(
  NAME ClangTidy.Upstream
  COMMAND "${IOJ_CLANG_TIDY_EXECUTABLE}" --verify-config
    "--config-file=${PROJECT_SOURCE_DIR}/native/.clang-tidy"
)
add_test(
  NAME ClangTidy.AnalysisDatabase
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_analysis_database.py"
    "${CMAKE_BINARY_DIR}/compile_commands.json"
)
set_tests_properties(ClangTidy.Upstream ClangTidy.AnalysisDatabase PROPERTIES LABELS "clang-tidy")
