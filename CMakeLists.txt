cmake_minimum_required(VERSION 4.4.2)



project(SandboxUnrealBuild LANGUAGES C CXX)
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 24)
  message(FATAL_ERROR "Native targets require Clang 24 or later.")
endif()
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
include(cmake/compiler_cache.cmake)
include(cmake/native_policy.cmake)
enable_testing()
include(cmake/test_environment.cmake)
include(cmake/runtime_dependencies.cmake)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

include(cmake/compiler_detection.cmake)
include(cmake/llvm_tools.cmake)
include(cmake/rust_host_tools.cmake)
include(cmake/ue_cache_vars.cmake)

ioj_is_msvc_frontend(IOJ_MSVC_FRONTEND)
ioj_is_clang_cl(IOJ_IS_CLANG_CL)

option(IOJ_WITH_UNREAL "Configure Unreal Engine integration and targets" ON)
option(IOJ_ENABLE_ASAN "Instrument native targets with AddressSanitizer" OFF)
option(IOJ_ENABLE_CLANG_TIDY "Configure upstream clang-tidy audits for native targets" OFF)
option(IOJ_BUILD_DEVELOPER_TOOLS "Configure developer applications and their test/build dependencies" ON)
option(IOJ_BUILD_LAYOUT_PLANNER "Build the Lispb layout tools and tests" OFF)
option(IOJ_BUILD_MESH_GEN "Build the legacy MeshGen library and its tests" OFF)
option(IOJ_LISPB_ONLY "Configure only the shared Lispb host build driver" OFF)

if(IOJ_LISPB_ONLY)
  include(cmake/lispb_host_tool.cmake)
  add_custom_target(lispb DEPENDS lispb-executable)
  return()
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_subdirectory(cmake)

if(IOJ_ENABLE_ASAN)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

set(IOJ_HAS_PYTHON ${Python3_Interpreter_FOUND})

sandbox_add_rust_host_tool(
  benchmark-tools
  IOJ_BENCHMARK_TOOLS
)

add_subdirectory(native)
add_subdirectory(tools)
add_subdirectory(lispb/materials)
add_subdirectory(unreal)
