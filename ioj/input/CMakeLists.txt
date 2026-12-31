target_sources(ioj
  PRIVATE
    src/logical/input_response.cpp
)
target_sources(ioj-exceptions
  PRIVATE
    src/logical/flight_input_state.cpp
    src/logical/logical_input_state.cpp
)
target_include_directories(ioj-common
  INTERFACE
    include
)

if(WIN32)
  target_sources(ioj-exceptions
    PRIVATE
      src/input_system.cpp
      src/physical/physical_input_state.cpp
      src/physical/physical_input_system.cpp
  )
  set_source_files_properties(
    src/input_system.cpp
    src/physical/physical_input_system.cpp
    TARGET_DIRECTORY ioj-exceptions
    PROPERTIES
      COMPILE_DEFINITIONS SDL_MAIN_HANDLED
      SKIP_PRECOMPILE_HEADERS ON
  )
  ioj_link_private_libraries(SDL3::SDL3-static)
endif()
