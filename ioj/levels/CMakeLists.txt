target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj
  PRIVATE
    src/level_definition.cpp
    src/minefield.cpp
    src/entity_validation.cpp
    src/logic_validation.cpp
    src/logic_payload_store.cpp
    src/camera_validation.cpp
    src/collision_grid_validation.cpp
    src/configuration_validation.cpp
    src/team_check.cpp
)

add_subdirectory(tests)
