# Run in tools/llvm from an x64 Visual Studio Native Tools prompt with bundled LLVM,
# MSVC 14.52.37025 and Windows SDK 10.0.22621.0.
# Set LLVM_ROOT to the install directory. Both workflows patch the adjacent
# llvm-project checkout in place at the revision specified below.
#
# cmake --workflow --preset production
# cmake --workflow --preset development
cmake_minimum_required(VERSION 4.4.2)

function(check_llvm_revision)
  set(revision 166de958b7622073e9198172e9786faae7aa43a3)

  execute_process(
    COMMAND git -C "${LLVM_SOURCE}" rev-parse HEAD
    OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
  )

  if(NOT head STREQUAL revision)
    message(FATAL_ERROR "Expected LLVM revision ${revision}, found ${head}")
  endif()
endfunction()

function(patch_llvm)
  set(git git -C "${LLVM_SOURCE}")
  set(pending)

  foreach(name IN ITEMS
    0002-fix-analyzer-control-dependency-lifetime.patch
    0004-add-ioj-clang-policy.patch
    0005-add-ioj-diagnostic-tables.patch
    0006-define-ioj-policy-preprocessor-marker.patch
  )
    set(patch "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/patches/${name}")
    execute_process(
      COMMAND ${git} apply --reverse --check "${patch}"
      RESULT_VARIABLE applied ERROR_QUIET
    )

    if(NOT applied EQUAL 0)
      list(APPEND pending "${patch}")
    endif()
  endforeach()

  if(pending)
    execute_process(COMMAND ${git} apply --check ${pending} COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND ${git} apply ${pending} COMMAND_ERROR_IS_FATAL ANY)
  endif()
endfunction()

if(CMAKE_SCRIPT_MODE_FILE)
  check_llvm_revision()
  patch_llvm()
  return()
endif()

project(IojLLVM LANGUAGES NONE)
include(ExternalProject)

file(TO_CMAKE_PATH "$ENV{LLVM_ROOT}" llvm_root)
get_filename_component(workspace "${llvm_root}" DIRECTORY)
set(LLVM_SOURCE "${workspace}/llvm-project" CACHE PATH "Pinned llvm-project checkout")
set(LLVM_BUILD "${CMAKE_BINARY_DIR}/llvm" CACHE PATH "LLVM build directory")
set(LLVM_INSTALL "${llvm_root}" CACHE PATH "LLVM installation directory")
set(LLVM_ENABLE_LTO Thin CACHE STRING "Use OFF for compiler development")

file(TO_CMAKE_PATH "$ENV{VCINSTALLDIR}/Tools/Llvm/x64/bin" bootstrap)
find_program(runtime_linker link.exe REQUIRED)
find_program(runtime_mt mt.exe REQUIRED)
set(runtime_tools "-DCMAKE_LINKER:FILEPATH=${runtime_linker}|-DCMAKE_MT:FILEPATH=${runtime_mt}")
set(policy "${CMAKE_CURRENT_SOURCE_DIR}/policy")

set(tools
  clang
  clang-format
  clang-scan-deps
  llvm-ar
  llvm-lib
  llvm-nm
  llvm-readobj
  lld
  clang-tidy
)

ExternalProject_Add(llvm
  SOURCE_DIR "${LLVM_SOURCE}"
  SOURCE_SUBDIR llvm
  BINARY_DIR "${LLVM_BUILD}"
  STEP_TARGETS patch configure build
  PATCH_COMMAND "${CMAKE_COMMAND}"
    "-DLLVM_SOURCE=<SOURCE_DIR>"
    -P "${CMAKE_CURRENT_LIST_FILE}"
  CMAKE_GENERATOR Ninja
  LIST_SEPARATOR "|"
  CMAKE_ARGS
    -DCMAKE_BUILD_TYPE=Release
    "-DCMAKE_INSTALL_PREFIX=${LLVM_INSTALL}"
    "-DCMAKE_C_COMPILER:FILEPATH=${bootstrap}/clang-cl.exe"
    "-DCMAKE_CXX_COMPILER:FILEPATH=${bootstrap}/clang-cl.exe"
    "-DCMAKE_LINKER:FILEPATH=${bootstrap}/lld-link.exe"
    "-DCMAKE_AR:FILEPATH=${bootstrap}/llvm-lib.exe"
    "-DCMAKE_RANLIB:FILEPATH=${bootstrap}/llvm-ranlib.exe"
    -DCMAKE_C_FLAGS_INIT=/clang:-march=native
    -DCMAKE_CXX_FLAGS_INIT=/clang:-march=native
    "-DLLVM_ENABLE_LTO=${LLVM_ENABLE_LTO}"
    -DLLVM_PARALLEL_LINK_JOBS=1
    "-DLLVM_ENABLE_PROJECTS=clang|clang-tools-extra|lld"
    -DLLVM_TARGETS_TO_BUILD=X86
    -DCLANG_ENABLE_CIR=OFF
    -DLLVM_ENABLE_RUNTIMES=compiler-rt
    -DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=OFF
    "-DBUILTINS_CMAKE_ARGS:STRING=${runtime_tools}"
    "-DRUNTIMES_CMAKE_ARGS:STRING=${runtime_tools}"
    -DCOMPILER_RT_DEFAULT_TARGET_ONLY=ON
    -DCOMPILER_RT_SANITIZERS_TO_BUILD=asan
    -DCOMPILER_RT_BUILD_SANITIZERS=ON
    -DCOMPILER_RT_INCLUDE_TESTS=OFF
    -DCOMPILER_RT_BUILD_XRAY=OFF
    -DCOMPILER_RT_BUILD_LIBFUZZER=OFF
    -DCOMPILER_RT_BUILD_PROFILE=OFF
    -DCOMPILER_RT_BUILD_CTX_PROFILE=OFF
    -DCOMPILER_RT_BUILD_MEMPROF=OFF
    -DCOMPILER_RT_BUILD_COPYPROF=OFF
    -DCOMPILER_RT_BUILD_ORC=OFF
    -DCOMPILER_RT_BUILD_GWP_ASAN=OFF
    -DLLVM_ENABLE_ASSERTIONS=OFF
    -DLLVM_ENABLE_PDB=ON
    -DLLVM_ENABLE_EH=OFF
    -DLLVM_ENABLE_RTTI=OFF
    -DLLVM_ENABLE_PLUGINS=OFF
    -DLLVM_EXPORT_SYMBOLS_FOR_PLUGINS=OFF
    -DCLANG_PLUGIN_SUPPORT=OFF
    -DCLANG_TOOLS_EXTRA_INCLUDE_TESTS=OFF
    -DLLVM_INCLUDE_EXAMPLES=OFF
    -DLLVM_INCLUDE_BENCHMARKS=OFF
    "-DIOJ_POLICY_SOURCE_DIR:PATH=${policy}"
  BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --target ${tools} runtimes
  BUILD_ALWAYS TRUE
  USES_TERMINAL_BUILD TRUE
  INSTALL_COMMAND ""
)

function(llvm_build_target name)
  add_custom_target(${name}
    COMMAND "${CMAKE_COMMAND}" --build "${LLVM_BUILD}" --target ${ARGN}
    USES_TERMINAL VERBATIM
  )
  add_dependencies(${name} llvm-configure)
endfunction()

llvm_build_target(llvm-compiler clang)
llvm_build_target(llvm-tidy clang-tidy)

add_custom_target(llvm-audit
  COMMAND python "${policy}/audit.py" --build-dir "${LLVM_BUILD}"
    --self-check-compiler "${LLVM_BUILD}/bin/clang-cl.exe"
  COMMAND "${LLVM_BUILD}/bin/clang-tidy.exe" --verify-config
    "--config-file=${CMAKE_CURRENT_SOURCE_DIR}/../../ioj/.clang-tidy"
  USES_TERMINAL VERBATIM
)
add_dependencies(llvm-audit llvm-build)

add_custom_target(llvm-install)
add_dependencies(llvm-install llvm-audit)
foreach(component IN ITEMS ${tools} clang-resource-headers builtins runtimes)
  add_custom_command(TARGET llvm-install POST_BUILD
    COMMAND "${CMAKE_COMMAND}" --install "${LLVM_BUILD}" --component "${component}"
    VERBATIM
  )
endforeach()

enable_testing()
foreach(source IN ITEMS
  restricted-types
  restricted-functions
  restricted-variables
  restricted-includes
  union
  union-declaration
  union-access
  bool-member
  optional-member
  virtual
  exceptions
  snake-case
  pascal-case
  bool-prefix
  field-suffix
  simulation/loop-condition-call
  simulation/loop-view-accessor-call
  simulation/loop-view-construction
)
  get_filename_component(test "${source}" NAME)
  add_test(
    NAME policy.${test}
    COMMAND "${LLVM_BUILD}/bin/clang-cl.exe"
      /Zs
      /std:c++latest
      /EHsc
      -Xclang -add-plugin
      -Xclang ioj-policy
      -Xclang -plugin-arg-ioj-policy
      -Xclang "config=${policy}/restrictions.json"
      -Xclang -plugin-arg-ioj-policy
      -Xclang "native-root=${policy}/tests"
      "-Wioj-${test}"
      -Xclang -verify
      "${policy}/tests/${source}.cpp"
  )
endforeach()
