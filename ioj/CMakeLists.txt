if(WIN32 AND NOT CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
  message(FATAL_ERROR "Ioj libraries require an MSVC-compatible ABI on Windows.")
endif()

add_library(ioj_no_rtti INTERFACE)
target_compile_options(ioj_no_rtti INTERFACE
  "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/GR->"
  "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>>:-fno-rtti>"
)

add_library(ioj_no_exceptions INTERFACE)
target_compile_options(ioj_no_exceptions
  INTERFACE
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/EHs-c->"
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>>:-fno-exceptions>"
)

add_library(ioj_defaults INTERFACE)
target_link_libraries(ioj_defaults INTERFACE
  ioj_no_rtti
  ioj::cxx_standard
  ioj::cxx_conformance
  ioj::abi
  ioj::asan
)

add_library(ioj-core-headers INTERFACE)
target_include_directories(ioj-core-headers
  INTERFACE
    core/include
)

# Apply privately after all ioj targets exist. The S7 wrapper is first-party, while
# the two mimalloc objects compile the vendored allocator directly as C++.
function(ioj_apply_directory_policy directory)
  get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(target IN LISTS targets)
    get_target_property(type "${target}" TYPE)
    if(type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY)$"
       AND NOT target MATCHES "^ioj-mimalloc-(implementation|prefix-probe)$")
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

add_library(ioj-common INTERFACE)
target_link_libraries(ioj-common
  INTERFACE
    ioj_defaults
    ioj-core-headers
    ioj-mimalloc
    TBB::tbb
)
target_compile_definitions(ioj-common
  INTERFACE
    IOJ_SHIPPING=$<STREQUAL:${UE_CONFIGURATION},Shipping>
)

add_library(ioj STATIC)
add_library(ioj-exceptions OBJECT)
target_link_libraries(ioj
  PUBLIC
    ioj-common
  PRIVATE
    ioj_no_exceptions
    ioj-exceptions
)
target_link_libraries(ioj-exceptions
  PRIVATE
    ioj-common
)
target_compile_options(ioj-exceptions
  PRIVATE
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/EHsc>"
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>>:-fexceptions>"
)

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
    ioj-mimalloc-tests
    check-generated-code
)
set_property(TARGET ioj-tests PROPERTY FOLDER "Ioj/Tests")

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

function(ioj_unreal_avx2_sources)
  if(IOJ_WITH_UNREAL)
    set_source_files_properties(${ARGN}
      TARGET_DIRECTORY ioj
      PROPERTIES
        SKIP_PRECOMPILE_HEADERS ON
        COMPILE_OPTIONS "$<TARGET_PROPERTY:ioj_unreal_avx2,INTERFACE_COMPILE_OPTIONS>"
    )
  endif()
endfunction()

add_subdirectory(profiling)
add_subdirectory(sbx_mimalloc)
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
  set(outputs ioj ioj-mimalloc tbb hwy)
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
