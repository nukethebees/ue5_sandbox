function(ioj_add_application_sources target)
  target_sources(${target}
    PRIVATE
      cli_args.cpp
      headless.cpp
  )
  target_include_directories(${target}
    PRIVATE
      ..
      include
  )
  target_link_libraries(${target}
    PRIVATE
      ioj
      CLI11::CLI11
  )
endfunction()

add_executable(ioj-headless)
ioj_add_application_sources(ioj-headless)
target_sources(ioj-headless
  PRIVATE
    headless_main.cpp
)
target_link_libraries(ioj-headless
  PRIVATE
    ioj::warnings
)
ioj_stage_runtime_dependencies(ioj-headless)
ioj_apply_abi(ioj-headless)
set_target_properties(ioj-headless PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(sdl_main_definitions SDL_MAIN_HANDLED)
if(WIN32)
  target_sources(ioj-exceptions
    PRIVATE
      input/input_system.cpp
      input/physical/physical_input_state.cpp
      input/physical/physical_input_system.cpp
  )
  target_include_directories(ioj-common
    INTERFACE
      include
  )
  foreach(target IN ITEMS ioj ioj-exceptions)
    target_include_directories(${target}
      PRIVATE
        ..
    )
  endforeach()
  set_source_files_properties(input/input_system.cpp input/physical/physical_input_system.cpp
    TARGET_DIRECTORY ioj
    PROPERTIES
      COMPILE_DEFINITIONS "${sdl_main_definitions}"
      SKIP_PRECOMPILE_HEADERS ON
  )
  ioj_link_private_libraries(SDL3::SDL3-static)
  add_subdirectory(tests)
endif()
