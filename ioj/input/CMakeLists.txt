target_sources(ioj
  PRIVATE
    src/logical/input_response.cpp
    src/logical/flight_input_state.cpp
    src/logical/logical_input_state.cpp
)
target_include_directories(ioj-common
  INTERFACE
    include
)

target_sources(ioj
  PRIVATE
    src/input_system.cpp
    src/physical/physical_input_state.cpp
    src/physical/physical_input_system.cpp
)

