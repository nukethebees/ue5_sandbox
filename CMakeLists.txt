cmake_minimum_required(VERSION 4.4.2)

project(IsleOfJebbers
  VERSION 0.1.1
  LANGUAGES C CXX
)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 24)
  message(FATAL_ERROR "Ioj targets require Clang 24 or later.")
endif()
if(NOT CMAKE_C_COMPILER_ID STREQUAL CMAKE_CXX_COMPILER_ID OR
   NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL CMAKE_CXX_COMPILER_FRONTEND_VARIANT)
  message(FATAL_ERROR "Ioj requires C and C++ to use the same Clang frontend.")
endif()

if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
  set(IOJ_IS_CLANG_CL TRUE)
else()
  set(IOJ_IS_CLANG_CL FALSE)
endif()
set(genex_cxx "$<COMPILE_LANGUAGE:CXX>")
set(genex_rc "$<COMPILE_LANGUAGE:RC>")

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
include(cmake/compiler_cache.cmake)
include(cmake/policy.cmake)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

include(cmake/llvm_tools.cmake)
include(cmake/unreal.cmake)
option(IOJ_WITH_UNREAL "Configure Unreal Engine integration and targets" ON)
option(IOJ_SHIPPING_BENCHMARKING "Instrument the Shipping game for benchmarks" OFF)
if(IOJ_SHIPPING_BENCHMARKING)
  if(NOT IOJ_WITH_UNREAL OR NOT UE_CONFIGURATION STREQUAL "Shipping")
    message(FATAL_ERROR "Shipping benchmarking requires the Unreal Shipping configuration")
  endif()
endif()
option(IOJ_ENABLE_ASAN "Instrument ioj targets with AddressSanitizer" OFF)
option(IOJ_ENABLE_CLANG_TIDY "Configure upstream clang-tidy audits for ioj targets" OFF)
option(IOJ_BUILD_DEVELOPER_TOOLS "Configure developer applications and their test/build dependencies" ON)

enable_testing()
include(cmake/game_version.cmake)
include(cmake/runtime_dependencies.cmake)
include(cmake/rust_host_tools.cmake)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_subdirectory(cmake)

if(IOJ_ENABLE_ASAN)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

include(ExternalProject)
set(lispb_release_dir "${PROJECT_SOURCE_DIR}/out/host-tools/lispb")
set(lispb_executable "${lispb_release_dir}/bin/lispb${CMAKE_EXECUTABLE_SUFFIX}")
ExternalProject_Add(lispb-release
  SOURCE_DIR "${PROJECT_SOURCE_DIR}"
  BINARY_DIR "${lispb_release_dir}"
  CONFIGURE_COMMAND "${CMAKE_COMMAND}" --preset win-x64-clangcl-release -S <SOURCE_DIR> -B <BINARY_DIR>
  BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --target lispb-executable
  BUILD_BYPRODUCTS "${lispb_executable}"
  BUILD_ALWAYS ON
  INSTALL_COMMAND ""
  EXCLUDE_FROM_ALL ON
)

sandbox_add_rust_host_tool(coj format_driver)
add_custom_target(format
  COMMAND "${format_driver}" format-files "${lispb_executable}"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  USES_TERMINAL
  VERBATIM
)
add_dependencies(format coj-executable lispb-release)

sandbox_add_rust_host_tool(
  benchmark-tools
  IOJ_BENCHMARK_TOOLS
)

set(IOJ_UNREAL_PROJECT_DIR "${PROJECT_SOURCE_DIR}/unreal")
add_subdirectory(ioj)
add_subdirectory(tools)
add_subdirectory(unreal)
