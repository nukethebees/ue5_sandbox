set(IOJ_NATIVE_OUTPUT_ROOT "${PROJECT_SOURCE_DIR}/Binaries/Native")

add_library(sandbox_native_no_rtti INTERFACE)
add_library(sandbox::native_no_rtti ALIAS sandbox_native_no_rtti)
target_compile_options(sandbox_native_no_rtti INTERFACE
  "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:/GR->"
  "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>>:-fno-rtti>"
)

add_library(ioj_build_configuration INTERFACE)
target_compile_definitions(ioj_build_configuration
  INTERFACE
    IOJ_SHIPPING=$<STREQUAL:${UE_CONFIGURATION},Shipping>
)

add_library(sandbox_native_defaults INTERFACE)
add_library(sandbox::native_defaults ALIAS sandbox_native_defaults)
target_link_libraries(sandbox_native_defaults INTERFACE
  sandbox::native_no_rtti
  ioj::cxx_standard
  ioj::cxx_conformance
  ioj::native_abi
  ioj::asan
  ioj::build_profiling
)

enable_language(C)

add_subdirectory(third_party EXCLUDE_FROM_ALL)

if(IOJ_WITH_UNREAL)
  set(IOJ_WITH_TRACY OFF)
  if(UE_CONFIGURATION MATCHES "^(Debug|DebugGame|Development)$")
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

  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(TracyClient PRIVATE -Wno-format -Wno-unused-value)
  elseif(MSVC)
    target_compile_options(TracyClient PRIVATE /wd4477 /wd4552)
  endif()
  set_target_properties(TracyClient PROPERTIES OUTPUT_NAME SandboxTracyClient)

  if(IOJ_WITH_UNREAL)
    set_target_properties(TracyClient PROPERTIES
      ARCHIVE_OUTPUT_DIRECTORY
        "${IOJ_NATIVE_OUTPUT_ROOT}/Tracy/${IOJ_NATIVE_TOOLCHAIN}/${UE_PLATFORM}/${UE_CONFIGURATION}"
      RUNTIME_OUTPUT_DIRECTORY
        "${IOJ_NATIVE_OUTPUT_ROOT}/Tracy/${IOJ_NATIVE_TOOLCHAIN}/${UE_PLATFORM}/${UE_CONFIGURATION}"
    )
  endif()
endif()

add_subdirectory(profiling)
add_subdirectory(sbx_mimalloc)
add_subdirectory(lispb)
if(IOJ_BUILD_LAYOUT_PLANNER)
  add_subdirectory(layout)
endif()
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
add_subdirectory(image)
if(IOJ_BUILD_MESH_GEN)
  add_subdirectory(mesh_gen)
endif()
add_subdirectory(shaders)

add_custom_target(native-tests
  DEPENDS
    codegen-tests
    kernel-codegen-tests
    native-core-tests
    native-ismc-tests
    native-gfx-tests
    native-ui-tests
    native-presentation-tests
    native-profiles-tests
    native-levels-tests
    native-soa-tests
    native-level-authoring-tests
    native-level-parser-tests
    native-simulation-tests
    native-simulation-benchmark-tests
    sandbox-image-tests
    sandbox-s7-tests
    native-s7-ast-tests
    sbx-mimalloc-tests
    slate-codegen-tests
    check-generated-code
)
if(WIN32 AND TARGET SDL3::SDL3-static)
  add_subdirectory(player/tests)
  add_dependencies(native-tests native-player-input-tests)
endif()
set_property(TARGET native-tests PROPERTY FOLDER "Sandbox/Native/Tests")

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
if(IOJ_NATIVE_POLICY_AVAILABLE)
  ioj_apply_native_directory_policy("${CMAKE_CURRENT_SOURCE_DIR}")
endif()
