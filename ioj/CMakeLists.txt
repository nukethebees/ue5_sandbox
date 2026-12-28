if(WIN32 AND NOT CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
  message(FATAL_ERROR "Ioj libraries require an MSVC-compatible ABI on Windows.")
endif()

include("${PROJECT_SOURCE_DIR}/cmake/compiler_options.cmake")

add_library(ioj_defaults INTERFACE)
add_library(ioj::defaults ALIAS ioj_defaults)
target_link_libraries(ioj_defaults
  INTERFACE
    ioj::cxx
    ioj::march
    ioj::abi
    ioj::asan
    ioj::werror
)

if(IOJ_IS_CLANG_CL)
  target_compile_options(ioj_defaults
    INTERFACE
      "$<${genex_cxx}:-fstrict-aliasing>"
      "$<${genex_cxx}:/GR->"
  )
else()
  target_compile_options(ioj_defaults
    INTERFACE
      "$<${genex_cxx}:-fno-rtti>"
  )
endif()

add_library(ioj-core-headers INTERFACE)
add_library(ioj::core_headers ALIAS ioj-core-headers)
target_include_directories(ioj-core-headers
  INTERFACE
    core/include
)

# Apply privately after all ioj targets exist, including the first-party S7 wrapper.
function(ioj_apply_directory_policy directory)
  get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(target IN LISTS targets)
    get_target_property(type "${target}" TYPE)
    if(type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY)$")
      target_link_libraries("${target}"
        PRIVATE
          "$<BUILD_LOCAL_INTERFACE:ioj::policy>"
      )
    endif()
  endforeach()
  get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
  foreach(child IN LISTS children)
    if(NOT child MATCHES "/ioj/third_party(/|$)")
      ioj_apply_directory_policy("${child}")
    endif()
  endforeach()
endfunction()

function(ioj_add_generated_static_checks target)
  set(patterns "")
  foreach(root IN LISTS ARGN)
    list(APPEND patterns "${root}/*.generated_static_checks.h")
  endforeach()

  file(GLOB_RECURSE headers CONFIGURE_DEPENDS ${patterns})
  list(REMOVE_DUPLICATES headers)
  list(SORT headers)

  set(includes "")
  foreach(header IN LISTS headers)
    string(APPEND includes "#include \"${header}\"\n")
  endforeach()

  set(source "${CMAKE_CURRENT_BINARY_DIR}/${target}_generated_static_checks.cpp")
  file(CONFIGURE OUTPUT "${source}" CONTENT "@includes@" @ONLY)
  if(headers)
    target_sources(${target}
      PRIVATE
        "${source}"
    )
    set_source_files_properties("${source}" PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
  endif()
endfunction()

if(IOJ_LISPB_HOST_BUILD)
  add_subdirectory(lispb)
  if(IOJ_POLICY_AVAILABLE)
    ioj_apply_directory_policy("${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
  return()
endif()

set(project_source_definitions IOJ_PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

add_library(ioj-common INTERFACE)
add_library(ioj::common ALIAS ioj-common)
target_link_libraries(ioj-common
  INTERFACE
    ioj::defaults
    ioj::core_headers
    TBB::tbb
)
if(UE_CONFIGURATION STREQUAL "Shipping")
  target_compile_definitions(ioj-common
    INTERFACE
      IOJ_SHIPPING=1
  )
else()
  target_compile_definitions(ioj-common
    INTERFACE
      IOJ_SHIPPING=0
  )
endif()

add_library(ioj STATIC)
add_library(ioj-exceptions OBJECT)
target_link_libraries(ioj
  PUBLIC
    ioj::common
  PRIVATE
    ioj-exceptions
)
target_link_libraries(ioj-exceptions
  PRIVATE
    ioj::common
)

if(IOJ_IS_CLANG_CL)
  target_compile_options(ioj
    PRIVATE
      /EHs-c-
  )
  target_compile_options(ioj-exceptions
    PRIVATE
      /EHsc
  )
else()
  target_compile_options(ioj
    PRIVATE
      -fno-exceptions
  )
  target_compile_options(ioj-exceptions
    PRIVATE
      -fexceptions
  )
endif()

foreach(target IN ITEMS ioj ioj-exceptions)
  target_link_libraries(${target}
    PRIVATE
      ioj::core_pch
  )
  ioj_enable_warnings(${target})
  ioj_apply_abi(${target})
endforeach()

function(ioj_link_private_libraries)
  foreach(target IN ITEMS ioj ioj-exceptions)
    target_link_libraries(${target}
      PRIVATE
        ${ARGN}
    )
  endforeach()
endfunction()

add_subdirectory(third_party EXCLUDE_FROM_ALL)

if(IOJ_WITH_UNREAL)
  set(IOJ_WITH_TRACY OFF)
  if(IOJ_SHIPPING_BENCHMARKING OR UE_CONFIGURATION MATCHES "^(Debug|DebugGame|Development)$")
    set(IOJ_WITH_TRACY ON)
  endif()
else()
  option(IOJ_ENABLE_PROFILING "Enable Tracy in standalone ioj targets" ON)
  set(IOJ_WITH_TRACY ${IOJ_ENABLE_PROFILING})
endif()
if(IOJ_WITH_TRACY)
  set(TRACY_ENABLE ON)
  set(TRACY_ON_DEMAND ON)
  set(TRACY_ONLY_LOCALHOST ON)
  set(TRACY_NO_BROADCAST ON)
  set(TRACY_NO_CRASH_HANDLER ON)
  set(TRACY_STATIC OFF)
  set(TRACY_MANUAL_LIFETIME ${IOJ_WITH_UNREAL})

  find_package(Threads REQUIRED)
  add_subdirectory(third_party/tracy EXCLUDE_FROM_ALL)
  ioj_apply_abi(TracyClient)
  target_link_libraries(TracyClient PRIVATE "$<BUILD_LOCAL_INTERFACE:ioj::asan>")

  target_compile_options(TracyClient PRIVATE -Wno-format -Wno-unused-value)
  set_target_properties(TracyClient PROPERTIES OUTPUT_NAME ioj-tracy)
endif()

add_custom_target(ioj-tests
  DEPENDS
    lispb-tests
    lispb-generated-cpp-tests
    check-generated-code
)
set_property(TARGET ioj-tests PROPERTY FOLDER "Ioj/Tests")

add_library(ioj_level_scripts INTERFACE)
add_library(ioj::level_scripts ALIAS ioj_level_scripts)
target_compile_definitions(ioj_level_scripts
  INTERFACE
    IOJ_LEVEL_SCRIPTS="${PROJECT_SOURCE_DIR}/LevelScripts"
)

function(ioj_test target label)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/core/tests/include")
  target_link_libraries(${target}
    PRIVATE
      ioj
      GTest::gtest_main
  )
  ioj_stage_runtime_dependencies(${target})
  ioj_enable_warnings(${target})
  ioj_apply_abi(${target})
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES LABELS "unit;all;ioj;${label}")
  add_dependencies(ioj-tests ${target})
endfunction()

function(ioj_unreal_optimized_sources)
  if(IOJ_WITH_UNREAL)
    set_source_files_properties(${ARGN}
      TARGET_DIRECTORY ioj
      PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON
        COMPILE_OPTIONS "${release_optimization_options}"
    )
  endif()
endfunction()

add_subdirectory(profiling)
add_subdirectory(lispb)
add_subdirectory(core)
add_subdirectory(ismc)
add_subdirectory(gfx)
add_subdirectory(ui)
add_subdirectory(s7)
add_subdirectory(levels)
add_subdirectory(profiles)
add_subdirectory(simulation)
add_subdirectory(presentation)
add_subdirectory(level_authoring)
add_subdirectory(simulation_benchmark)
add_subdirectory(shaders)
if(WIN32)
  add_subdirectory(audio)
endif()
add_subdirectory(app)

set(static_check_roots
  "${CMAKE_CURRENT_SOURCE_DIR}/core/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/gfx/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/ismc/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/levels/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/presentation/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/presentation/bridge/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/s7/data/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/simulation/include"
)
if(WIN32)
  list(APPEND static_check_roots "${CMAKE_CURRENT_SOURCE_DIR}/app")
endif()
ioj_add_generated_static_checks(ioj ${static_check_roots})

if(IOJ_WITH_UNREAL)
  set(configuration "${UE_CONFIGURATION}")
  if(IOJ_SHIPPING_BENCHMARKING)
    set(configuration ShippingBenchmarking)
  endif()
  set(ioj_output "${PROJECT_SOURCE_DIR}/out/ioj/${UE_PLATFORM}/${configuration}")
  set(outputs ioj tbb hwy)
  if(IOJ_WITH_TRACY)
    list(APPEND outputs TracyClient)
  endif()
  set_target_properties(${outputs} PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${ioj_output}"
    RUNTIME_OUTPUT_DIRECTORY "${ioj_output}"
  )
endif()

if(IOJ_POLICY_AVAILABLE)
  ioj_apply_directory_policy("${CMAKE_CURRENT_SOURCE_DIR}")
endif()
