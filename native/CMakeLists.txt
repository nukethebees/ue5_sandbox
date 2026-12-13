if(WIN32 AND NOT CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
  message(FATAL_ERROR "Native libraries require an MSVC-compatible ABI on Windows.")
endif()

function(ioj_unreal_output component)
  if(IOJ_WITH_UNREAL)
    set(directory "${PROJECT_SOURCE_DIR}/out/native-libs/${component}/${IOJ_NATIVE_TOOLCHAIN}/${UE_PLATFORM}/${UE_CONFIGURATION}")
    foreach(target IN LISTS ARGN)
      set_target_properties(${target} PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${directory}")
      get_target_property(type ${target} TYPE)
      if(type STREQUAL "SHARED_LIBRARY")
        set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${directory}")
      endif()
    endforeach()
  endif()
endfunction()

add_library(sandbox_native_no_rtti INTERFACE)
add_library(sandbox::native_no_rtti ALIAS sandbox_native_no_rtti)
target_compile_options(sandbox_native_no_rtti INTERFACE
  "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/GR->"
  "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>>:-fno-rtti>"
)

add_library(sandbox_native_defaults INTERFACE)
add_library(sandbox::native_defaults ALIAS sandbox_native_defaults)
target_link_libraries(sandbox_native_defaults INTERFACE
  sandbox::native_no_rtti
  ioj::cxx_standard
  ioj::cxx_conformance
  ioj::native_abi
  ioj::asan
)

add_library(native-core-headers INTERFACE)
target_include_directories(native-core-headers
  INTERFACE
    core/include
)

# Apply privately after all native targets exist. The S7 wrapper is first-party, while
# the two mimalloc objects compile the vendored allocator directly as C++.
function(ioj_apply_native_directory_policy directory)
  get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(target IN LISTS targets)
    get_target_property(type "${target}" TYPE)
    if(type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY)$"
       AND NOT target MATCHES "^sbx-mimalloc-(implementation|prefix-probe)$")
      target_link_libraries("${target}"
        PRIVATE
          "$<BUILD_LOCAL_INTERFACE:ioj::native_policy>"
      )
    endif()
  endforeach()
  get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
  foreach(child IN LISTS children)
    if(NOT child MATCHES "/native/third_party(/|$)")
      ioj_apply_native_directory_policy("${child}")
    endif()
  endforeach()
endfunction()

if(IOJ_LISPB_HOST_BUILD)
  add_subdirectory(lispb)
  if(IOJ_NATIVE_POLICY_AVAILABLE)
    ioj_apply_native_directory_policy("${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
  return()
endif()

add_library(ioj_build_configuration INTERFACE)
target_compile_definitions(ioj_build_configuration
  INTERFACE
    IOJ_SHIPPING=$<STREQUAL:${UE_CONFIGURATION},Shipping>
)

add_subdirectory(third_party EXCLUDE_FROM_ALL)

if(IOJ_WITH_UNREAL)
  set(IOJ_WITH_TRACY OFF)
  if(IOJ_SHIPPING_BENCHMARKING OR UE_CONFIGURATION MATCHES "^(Debug|DebugGame|Development)$")
    set(IOJ_WITH_TRACY ON)
  endif()
else()
  option(IOJ_ENABLE_PROFILING "Enable Tracy in standalone native targets" ON)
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
  ioj_apply_native_abi(TracyClient)
  target_link_libraries(TracyClient PRIVATE "$<BUILD_LOCAL_INTERFACE:ioj::asan>")

  target_compile_options(TracyClient PRIVATE -Wno-format -Wno-unused-value)
  set_target_properties(TracyClient PROPERTIES OUTPUT_NAME SandboxTracyClient)

  ioj_unreal_output(Tracy TracyClient)
endif()

add_custom_target(native-tests
  DEPENDS
    codegen-tests
    kernel-codegen-tests
    sbx-mimalloc-tests
    slate-codegen-tests
    check-generated-code
)
set_property(TARGET native-tests PROPERTY FOLDER "Sandbox/Native/Tests")

function(ioj_native_test target label)
  target_link_libraries(${target} PRIVATE GTest::gtest_main)
  ioj_enable_warnings(${target})
  ioj_apply_native_abi(${target})
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES LABELS "unit;all;native;${label}")
  add_dependencies(native-tests ${target})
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
add_subdirectory(player)

if(IOJ_NATIVE_POLICY_AVAILABLE)
  ioj_apply_native_directory_policy("${CMAKE_CURRENT_SOURCE_DIR}")
endif()
