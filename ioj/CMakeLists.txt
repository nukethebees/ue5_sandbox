if(WIN32 AND NOT CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
  message(FATAL_ERROR "Ioj libraries require an MSVC-compatible ABI on Windows.")
endif()

add_library(ioj_defaults INTERFACE)
add_library(ioj::defaults ALIAS ioj_defaults)
target_link_libraries(ioj_defaults
  INTERFACE
    ioj::cxx
    ioj::march
    ioj::asan
    ioj::werror
    "$<BUILD_LOCAL_INTERFACE:ioj::policy>"
)

if(WIN32)
  set(genex_executable "$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>")
  target_sources(ioj_defaults
    INTERFACE
      "$<${genex_executable}:${CMAKE_CURRENT_SOURCE_DIR}/utf8.manifest>"
      "$<${genex_executable}:${CMAKE_CURRENT_SOURCE_DIR}/core/src/utf8_startup.cpp>"
  )
endif()

if(IOJ_IS_CLANG_CL)
  set(default_options -fstrict-aliasing /GR-)
else()
  set(default_options -fno-rtti)
endif()
target_compile_options(ioj_defaults
  INTERFACE
    "$<${genex_cxx}:${default_options}>"
)

add_library(ioj-core-headers INTERFACE)
add_library(ioj::core_headers ALIAS ioj-core-headers)
target_include_directories(ioj-core-headers
  INTERFACE
    core/include
)

set(project_source_definitions IOJ_PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

add_library(ioj-common INTERFACE)
add_library(ioj::common ALIAS ioj-common)
target_link_libraries(ioj-common
  INTERFACE
    ioj::defaults
    ioj::core_headers
    TBB::tbb
)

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
  set(exceptions_disabled /EHs-c-)
  set(exceptions_enabled /EHsc)
else()
  set(exceptions_disabled -fno-exceptions)
  set(exceptions_enabled -fexceptions)
endif()
target_compile_options(ioj
  PRIVATE
    ${exceptions_disabled}
)
target_compile_options(ioj-exceptions
  PRIVATE
    ${exceptions_enabled}
)

foreach(target IN ITEMS ioj ioj-exceptions)
  target_link_libraries(${target}
    PRIVATE
      ioj::core_pch
      ioj::warnings
  )
endforeach()

function(ioj_link_private_libraries)
  foreach(target IN ITEMS ioj ioj-exceptions)
    target_link_libraries(${target}
      PRIVATE
        ${ARGN}
    )
  endforeach()
endfunction()

option(IOJ_ENABLE_PROFILING "Enable Tracy in standalone ioj targets" ON)

add_subdirectory(third_party EXCLUDE_FROM_ALL)

if(WIN32)
  add_library(ioj-sdl INTERFACE)
  add_library(ioj::sdl ALIAS ioj-sdl)
  target_link_libraries(ioj-sdl
    INTERFACE
      SDL3::SDL3-static
  )
  target_compile_definitions(ioj-sdl
    INTERFACE
      SDL_MAIN_HANDLED
  )
  ioj_link_private_libraries(ioj::sdl)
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
      ioj::warnings
      GTest::gtest_main
  )
  ioj_stage_runtime_dependencies(${target})
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES LABELS "unit;all;ioj;${label}")
  add_dependencies(ioj-tests ${target})
endfunction()

add_subdirectory(profiling)
add_subdirectory(lispb)
add_subdirectory(core)
add_subdirectory(ismc)
add_subdirectory(gfx)
add_subdirectory(ui)
add_subdirectory(input)
add_subdirectory(s7)
add_subdirectory(levels)
add_subdirectory(profiles)
add_subdirectory(simulation)
add_subdirectory(presentation)
add_subdirectory(level_authoring)
if(WIN32)
  add_subdirectory(audio)
endif()
add_subdirectory(app)
add_subdirectory(renderer)

set(static_check_roots
  "${CMAKE_CURRENT_SOURCE_DIR}/core/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/gfx/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/input/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/ismc/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/levels/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/presentation/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/presentation/bridge/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/s7/data/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/simulation/include"
)
ioj_add_generated_static_checks(ioj ${static_check_roots})

