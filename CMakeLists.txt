cmake_minimum_required(VERSION 4.4.2)

project(IsleOfJebbers
  VERSION 0.1.1
  LANGUAGES C CXX
)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 24)
  message(FATAL_ERROR "Native targets require Clang 24 or later.")
endif()
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
include(cmake/compiler_cache.cmake)
include(cmake/native_policy.cmake)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

include(cmake/llvm_tools.cmake)

if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
  set(IOJ_IS_CLANG_CL TRUE)
else()
  set(IOJ_IS_CLANG_CL FALSE)
endif()

if(IOJ_LISPB_HOST_BUILD)
  add_subdirectory(cmake)
  add_subdirectory(native)
  return()
endif()

include(cmake/ue_cache_vars.cmake)
option(IOJ_WITH_UNREAL "Configure Unreal Engine integration and targets" ON)
option(IOJ_SHIPPING_BENCHMARKING "Instrument the Shipping game for benchmarks" OFF)
if(IOJ_SHIPPING_BENCHMARKING)
  if(NOT IOJ_WITH_UNREAL OR NOT UE_CONFIGURATION STREQUAL "Shipping")
    message(FATAL_ERROR "Shipping benchmarking requires the Unreal Shipping configuration")
  endif()
  # Keep instrumented libraries separate from the release game's link inputs.
  string(APPEND IOJ_NATIVE_TOOLCHAIN "-benchmarking")
endif()
option(IOJ_ENABLE_ASAN "Instrument native targets with AddressSanitizer" OFF)
option(IOJ_ENABLE_CLANG_TIDY "Configure upstream clang-tidy audits for native targets" OFF)
option(IOJ_BUILD_DEVELOPER_TOOLS "Configure developer applications and their test/build dependencies" ON)
option(IOJ_LISPB_ONLY "Configure only the shared Lispb host build driver" OFF)

if(IOJ_LISPB_ONLY)
  include(cmake/lispb_host_tool.cmake)
  include(cmake/rust_host_tools.cmake)
  sandbox_add_rust_host_tool(coj format_driver)
  add_custom_target(format
    COMMAND "${format_driver}" format-files "$<TARGET_FILE:lispb-executable>"
    DEPENDS coj-executable lispb-executable
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
  )
  add_custom_target(lispb DEPENDS lispb-executable)
  return()
endif()

enable_testing()
include(cmake/game_version.cmake)
include(cmake/test_environment.cmake)
include(cmake/runtime_dependencies.cmake)
include(cmake/rust_host_tools.cmake)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_subdirectory(cmake)

if(IOJ_ENABLE_ASAN)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

sandbox_add_rust_host_tool(
  benchmark-tools
  IOJ_BENCHMARK_TOOLS
)

set(IOJ_UNREAL_PROJECT_DIR "${PROJECT_SOURCE_DIR}/unreal")
add_subdirectory(native)
add_subdirectory(tools)
add_subdirectory(lispb/materials)
add_subdirectory(unreal)
