add_library(native-presentation STATIC)
target_sources(native-presentation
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
target_include_directories(native-presentation
  PUBLIC
    include
)
target_link_libraries(native-presentation
  PUBLIC
    native-presentation-interface
    native-core
    native-levels
    native-ui
  PRIVATE
    native-simulation
)
ioj_enable_warnings(native-presentation)
ioj_apply_native_abi(native-presentation)
ioj_unreal_output(Presentation native-presentation)
