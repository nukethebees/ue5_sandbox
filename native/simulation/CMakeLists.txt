include(target_policy.cmake)

add_library(native-simulation STATIC)

add_subdirectory(src)
add_subdirectory(include)

ioj_apply_native_abi(native-simulation)
target_include_directories(native-simulation
  PUBLIC
    include
)
ioj_enable_warnings(native-simulation)

target_link_libraries(native-simulation
  PUBLIC
    sandbox::native_defaults
    native-core
    native-levels
    sandbox::profiling-api
  PRIVATE
    ioj::core_pch
    sandbox::profiling
    "$<$<BOOL:${IOJ_WITH_UNREAL}>:ioj::unreal_avx2>"
)
set_target_properties(native-simulation PROPERTIES
  OUTPUT_NAME SandboxNativeSimulation
)

if(IOJ_WITH_UNREAL)
  set_target_properties(native-simulation PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY
      "${IOJ_NATIVE_OUTPUT_ROOT}/Simulation/${IOJ_NATIVE_TOOLCHAIN}/${UE_PLATFORM}/${UE_CONFIGURATION}"
  )
endif()

add_subdirectory(tests)
