cmake_minimum_required(VERSION 4.4.2)

project(IsleOfJebbers
  VERSION 0.1.1
  LANGUAGES C CXX
)

set(IOJ_IS_CLANG FALSE)
set(IOJ_IS_CLANG_CL FALSE)
set(IOJ_IS_CLANG_GNU FALSE)

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  set(IOJ_IS_CLANG TRUE)  
endif()

if(NOT IOJ_IS_CLANG OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 24)
  message(FATAL_ERROR "Ioj targets require Clang 24 or later.")
endif()
if(NOT CMAKE_C_COMPILER_ID STREQUAL CMAKE_CXX_COMPILER_ID OR
   NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL CMAKE_CXX_COMPILER_FRONTEND_VARIANT)
  message(FATAL_ERROR "Ioj requires C and C++ to use the same Clang frontend.")
endif()

if (IOJ_IS_CLANG)
  if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    set(IOJ_IS_CLANG_CL TRUE)
  endif()

  if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
    set(IOJ_IS_CLANG_GNU TRUE)
  endif()
endif()

set(genex_cxx "$<COMPILE_LANGUAGE:CXX>")
set(genex_rc "$<COMPILE_LANGUAGE:RC>")

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
include(cmake/compiler_cache.cmake)
include(cmake/policy.cmake)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

include(cmake/llvm_tools.cmake)
option(IOJ_ENABLE_ASAN "Instrument ioj targets with AddressSanitizer" OFF)
option(IOJ_ENABLE_CLANG_TIDY "Configure upstream clang-tidy audits for ioj targets" OFF)


set(gpu_debug_default OFF)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(gpu_debug_default ON)
endif()
option(IOJ_DEBUG_GPU "Enable GPU debugging and validation" ${gpu_debug_default})

enable_testing()

include("cmake/game_version.cmake")
include("cmake/runtime_dependencies.cmake")
include("cmake/compiler_options.cmake")
include("cmake/generated_static_checks.cmake")

option(IOJ_BEE_BOOTSTRAP "Build host Bee using checked-in generated headers" OFF)
add_executable(host-bee IMPORTED)
set(bee_path "${PROJECT_SOURCE_DIR}/out/host-tools/bin/bee${CMAKE_EXECUTABLE_SUFFIX}")
if(NOT IOJ_BEE_BOOTSTRAP AND NOT EXISTS "${bee_path}")
  message(STATUS "Tool missing: bee\nUse ./scripts/CompileTools.ps1 bee.")
endif()

set_target_properties(host-bee PROPERTIES
  IMPORTED_LOCATION "${bee_path}"
)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_subdirectory(cmake)

if(IOJ_ENABLE_ASAN)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

add_subdirectory(ioj)
