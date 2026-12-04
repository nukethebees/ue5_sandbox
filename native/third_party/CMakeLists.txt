set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
add_subdirectory(googletest EXCLUDE_FROM_ALL)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
set(JSON_SystemInclude ON CACHE BOOL "" FORCE)
add_subdirectory(nlohmann_json EXCLUDE_FROM_ALL)

set(CLI11_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(cli11 EXCLUDE_FROM_ALL)

add_subdirectory(oneTBB_integration EXCLUDE_FROM_ALL)

if(IOJ_BUILD_DEVELOPER_TOOLS OR IOJ_WITH_UNREAL)
  if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|x86_64)$")
    set(SDL_CPU_X64 ON CACHE BOOL "Detected architecture X64" FORCE)
  endif()
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  add_subdirectory(sdl EXCLUDE_FROM_ALL)
endif()

foreach(google_test_target IN ITEMS gtest gtest_main)
  target_link_libraries(${google_test_target}
    PRIVATE
      ioj::asan
  )
  ioj_apply_native_abi(${google_test_target})
endforeach()

set(HWY_ENABLE_CONTRIB OFF CACHE BOOL "" FORCE)
set(HWY_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(HWY_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(HWY_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(HWY_ENABLE_LIST_TARGETS OFF CACHE BOOL "" FORCE)
add_subdirectory(highway SYSTEM EXCLUDE_FROM_ALL)
target_link_libraries(hwy
  PRIVATE
    ioj::asan
)
ioj_apply_native_abi(hwy)

if(IOJ_WITH_UNREAL)
  add_library(player-diagnostics-gui STATIC EXCLUDE_FROM_ALL)
  target_sources(player-diagnostics-gui
    PRIVATE
      imgui/imgui.cpp
      imgui/imgui_draw.cpp
      imgui/imgui_tables.cpp
      imgui/imgui_widgets.cpp
      imgui/backends/imgui_impl_sdl3.cpp
      imgui/backends/imgui_impl_sdlrenderer3.cpp
      implot/implot.cpp
      implot/implot_items.cpp
      implot3d/implot3d.cpp
      implot3d/implot3d_items.cpp
      implot3d/implot3d_meshes.cpp
  )
  target_include_directories(player-diagnostics-gui SYSTEM
    PUBLIC
      "${CMAKE_CURRENT_SOURCE_DIR}/imgui"
      "${CMAKE_CURRENT_SOURCE_DIR}/implot"
      "${CMAKE_CURRENT_SOURCE_DIR}/implot3d"
  )
  target_link_libraries(player-diagnostics-gui
    PRIVATE
      SDL3::SDL3-static
      ioj::asan
  )
  set_target_properties(player-diagnostics-gui PROPERTIES UNITY_BUILD OFF)
  ioj_apply_native_abi(player-diagnostics-gui)

  set_target_properties(hwy PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY
      "${IOJ_NATIVE_OUTPUT_ROOT}/Highway/${IOJ_NATIVE_TOOLCHAIN}/${UE_PLATFORM}/${UE_CONFIGURATION}"
  )
  add_library(cpu_features STATIC EXCLUDE_FROM_ALL)
  add_library(CpuFeatures::cpu_features ALIAS cpu_features)
  target_sources(cpu_features
    PRIVATE
      cpu_features/src/impl_x86_windows.c
  )
  set_property(TARGET cpu_features PROPERTY C_STANDARD 99)
  target_include_directories(cpu_features
    PUBLIC
      "${CMAKE_CURRENT_SOURCE_DIR}/cpu_features/include"
  )
  ioj_apply_native_abi(cpu_features)
endif()

set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_DOXYGEN OFF CACHE BOOL "" FORCE)
set(BENCHMARK_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(BENCHMARK_INSTALL_TOOLS OFF CACHE BOOL "" FORCE)
add_subdirectory(benchmark EXCLUDE_FROM_ALL)

foreach(google_benchmark_target IN ITEMS benchmark benchmark_main)
  target_link_libraries(${google_benchmark_target}
    PRIVATE
      "$<BUILD_LOCAL_INTERFACE:ioj::asan>"
  )
  ioj_apply_native_abi(${google_benchmark_target})
endforeach()
