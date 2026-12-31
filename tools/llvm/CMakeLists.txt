# Run in tools/llvm from an x64 Visual Studio Native Tools prompt with bundled LLVM,
# MSVC 14.52.37025 and Windows SDK 10.0.22621.0.
# Set LLVM_ROOT to the install directory beside the pinned llvm-project checkout.
# Run the patch preset on a fresh checkout or after patch changes, then choose a workflow.
#
# cmake --preset patch
# cmake --workflow --preset production
# cmake --workflow --preset development
cmake_minimum_required(VERSION 4.4.2)

project(IojLLVM LANGUAGES NONE)
option(LLVM_PATCH_ONLY "Apply LLVM patches and stop" OFF)

if(NOT DEFINED ENV{LLVM_ROOT})
  message(FATAL_ERROR "Set LLVM_ROOT to the LLVM installation directory.")
endif()

file(TO_CMAKE_PATH "$ENV{LLVM_ROOT}" llvm_root)
get_filename_component(workspace "${llvm_root}" DIRECTORY)
set(LLVM_SOURCE "${workspace}/llvm-project" CACHE PATH "Pinned llvm-project checkout")

find_program(git_executable git REQUIRED)

function(check_llvm_revision)
  set(revision 166de958b7622073e9198172e9786faae7aa43a3)

  execute_process(
    COMMAND "${git_executable}" -C "${LLVM_SOURCE}" rev-parse HEAD
    OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
  )

  if(NOT head STREQUAL revision)
    message(FATAL_ERROR "Expected LLVM revision ${revision}, found ${head}")
  endif()
endfunction()

function(patch_llvm)
  set(git "${git_executable}" -C "${LLVM_SOURCE}")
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

check_llvm_revision()
if(LLVM_PATCH_ONLY)
  patch_llvm()
  return()
endif()

include(ExternalProject)
set(LLVM_BUILD "${CMAKE_BINARY_DIR}/llvm" CACHE PATH "LLVM build directory")
set(LLVM_ENABLE_LTO Thin CACHE STRING "Use OFF for compiler development")

file(TO_CMAKE_PATH "$ENV{VCINSTALLDIR}/Tools/Llvm/x64/bin" bootstrap)
foreach(tool IN ITEMS clang-cl lld-link llvm-lib llvm-ranlib)
  find_program(bootstrap_${tool} "${tool}.exe" HINTS "${bootstrap}" NO_DEFAULT_PATH NO_CACHE REQUIRED)
endforeach()

find_program(python_executable python REQUIRED)
find_program(runtime_linker link.exe REQUIRED)
find_program(runtime_mt mt.exe REQUIRED)

set(runtime_tools "-DCMAKE_LINKER:FILEPATH=${runtime_linker}|-DCMAKE_MT:FILEPATH=${runtime_mt}")
set(policy "${CMAKE_CURRENT_SOURCE_DIR}/policy")

set(distribution_components
  clang
  clang-resource-headers
  clang-format
  clang-scan-deps
  llvm-ar
  llvm-lib
  llvm-nm
  llvm-readobj
  lld
  clang-tidy
  builtins
  runtimes
)
list(JOIN distribution_components "|" distribution)

ExternalProject_Add(llvm
  EXCLUDE_FROM_ALL TRUE
  SOURCE_DIR "${LLVM_SOURCE}"
  SOURCE_SUBDIR llvm
  BINARY_DIR "${LLVM_BUILD}"
  INSTALL_DIR "${llvm_root}"
  STEP_TARGETS configure build test install
  CMAKE_GENERATOR Ninja
  LIST_SEPARATOR "|"
  CMAKE_ARGS
    -DCMAKE_BUILD_TYPE=Release
    "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>"
    "-DLLVM_DISTRIBUTION_COMPONENTS=${distribution}"
    "-DCMAKE_C_COMPILER:FILEPATH=${bootstrap_clang-cl}"
    "-DCMAKE_CXX_COMPILER:FILEPATH=${bootstrap_clang-cl}"
    "-DCMAKE_LINKER:FILEPATH=${bootstrap_lld-link}"
    "-DCMAKE_AR:FILEPATH=${bootstrap_llvm-lib}"
    "-DCMAKE_RANLIB:FILEPATH=${bootstrap_llvm-ranlib}"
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
  BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --target distribution
  BUILD_ALWAYS TRUE
  USES_TERMINAL_BUILD TRUE
  TEST_BEFORE_INSTALL TRUE
  TEST_COMMAND "${python_executable}" "${policy}/audit.py" --build-dir <BINARY_DIR>
    --self-check-compiler "<BINARY_DIR>/bin/clang-cl.exe"
    COMMAND "<BINARY_DIR>/bin/clang-tidy.exe" --verify-config
      "--config-file=${CMAKE_CURRENT_SOURCE_DIR}/../../ioj/.clang-tidy"
  USES_TERMINAL_TEST TRUE
  INSTALL_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --target install-distribution
  USES_TERMINAL_INSTALL TRUE
)

# A default build must stop before installation.
add_custom_target(toolchain ALL)
add_dependencies(toolchain llvm-build)

function(llvm_build_target name)
  add_custom_target(${name}
    COMMAND "${CMAKE_COMMAND}" --build "${LLVM_BUILD}" --target ${ARGN}
    USES_TERMINAL VERBATIM
  )
  add_dependencies(${name} llvm-configure)
endfunction()

llvm_build_target(llvm-compiler clang)
llvm_build_target(llvm-tidy clang-tidy)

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
