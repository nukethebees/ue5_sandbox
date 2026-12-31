set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
add_subdirectory(googletest EXCLUDE_FROM_ALL)

set(CLI11_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(cli11 EXCLUDE_FROM_ALL)

add_subdirectory(oneTBB_integration EXCLUDE_FROM_ALL)

if(WIN32)
  add_library(miniaudio STATIC EXCLUDE_FROM_ALL)
  target_sources(miniaudio
    PRIVATE
      miniaudio/miniaudio.c
  )
  target_include_directories(miniaudio SYSTEM
    PUBLIC
      "${CMAKE_CURRENT_SOURCE_DIR}/miniaudio"
  )
  target_link_libraries(miniaudio
    PRIVATE
      ioj::asan
  )
  ioj_apply_abi(miniaudio)

  add_library(imgui STATIC EXCLUDE_FROM_ALL)
  target_sources(imgui
    PRIVATE
      imgui/imgui.cpp
      imgui/imgui_draw.cpp
      imgui/imgui_tables.cpp
      imgui/imgui_widgets.cpp
  )
  target_include_directories(imgui SYSTEM
    PUBLIC
      "${CMAKE_CURRENT_SOURCE_DIR}/imgui"
  )
  target_link_libraries(imgui
    PRIVATE
      ioj::asan
  )
  ioj_apply_abi(imgui)

  if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|x86_64)$")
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
  ioj_apply_abi(${google_test_target})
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
ioj_apply_abi(hwy)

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
  ioj_apply_abi(${google_benchmark_target})
endforeach()

if(IOJ_ENABLE_PROFILING)
  set(TRACY_ENABLE ON)
  set(TRACY_ON_DEMAND OFF)
  set(TRACY_ONLY_LOCALHOST ON)
  set(TRACY_NO_BROADCAST ON)
  set(TRACY_NO_CRASH_HANDLER ON)
  set(TRACY_STATIC ON)
  set(TRACY_MANUAL_LIFETIME ON)

  find_package(Threads REQUIRED)
  add_subdirectory(tracy EXCLUDE_FROM_ALL)
  ioj_apply_abi(TracyClient)
  target_link_libraries(TracyClient
    PRIVATE
      "$<BUILD_LOCAL_INTERFACE:ioj::asan>"
  )
  target_compile_options(TracyClient
    PRIVATE
      -Wno-format
      -Wno-unused-value
  )
  set_target_properties(TracyClient PROPERTIES OUTPUT_NAME ioj-tracy)
endif()
