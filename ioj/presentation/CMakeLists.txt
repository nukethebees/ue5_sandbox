target_include_directories(ioj
  PUBLIC
    include
)
target_sources(ioj
  PRIVATE
    src/audio_source_library.cpp
    src/soft_target.cpp
    src/entity_overlay.cpp
    src/explosions.cpp
    src/level_presentation_systems.cpp
    src/observer_camera.cpp
    src/hud_model.cpp
    src/sparks.cpp
)

add_subdirectory(bridge)
add_subdirectory(tests)
