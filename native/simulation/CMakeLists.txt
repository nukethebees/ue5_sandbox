include(target_policy.cmake)

add_library(native-simulation STATIC)
add_library(native-simulation-highway-avx2 OBJECT)
target_sources(native-simulation-highway-avx2
  PRIVATE
    src/entities/motion_highway.cpp
    src/infrastructure/power_highway.cpp
)
set_target_properties(native-simulation-highway-avx2 PROPERTIES UNITY_BUILD OFF)
target_compile_definitions(native-simulation-highway-avx2 PRIVATE HWY_COMPILE_ONLY_STATIC)
target_link_libraries(native-simulation-highway-avx2
  PRIVATE
    hwy
    sandbox::native_defaults
    ioj::fp_precise
    ioj::arch_avx2
)
if(MSVC)
  target_compile_options(native-simulation-highway-avx2
    PRIVATE
      /clang:-maes /clang:-mpclmul /clang:-mbmi2 /clang:-mfma /clang:-mf16c
  )
else()
  target_compile_options(native-simulation-highway-avx2
    PRIVATE
      -maes -mpclmul -mbmi2 -mfma -mf16c
  )
endif()
ioj_apply_native_abi(native-simulation-highway-avx2)
ioj_enable_warnings(native-simulation-highway-avx2)
target_sources(native-simulation
  PRIVATE
    src/entities/motion.cpp
)

add_subdirectory(src)
add_subdirectory(include)

ioj_apply_native_abi(native-simulation)
target_include_directories(native-simulation
  PUBLIC
    include
)
ioj_enable_warnings(native-simulation)
if(IOJ_WITH_TRACY)
  target_compile_definitions(native-simulation
    PRIVATE
      IOJ_WITH_TRACY
  )
endif()

target_link_libraries(native-simulation
  PUBLIC
    sandbox::native_defaults
    native-core
    native-levels
    "$<$<BOOL:${IOJ_WITH_TRACY}>:sandbox::profiling-api>"
  PRIVATE
    ioj::core_pch
    hwy
    native-simulation-highway-avx2
    "$<$<BOOL:${IOJ_WITH_TRACY}>:sandbox::profiling>"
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
