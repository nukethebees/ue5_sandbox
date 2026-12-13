add_library(native-ui STATIC)
target_sources(native-ui
  PRIVATE
    src/entity_overlay.cpp
    src/graph_plot.cpp
    src/heatmap_2d.cpp
    src/histogram.cpp
    src/radar_2d.cpp
    src/radar.cpp
    src/settings_slider.cpp
    src/stacked_bar_chart.cpp
)
target_include_directories(native-ui
  PUBLIC
    include
)
target_link_libraries(native-ui
  PUBLIC
    sandbox::native_defaults
    native-core
)
ioj_enable_warnings(native-ui)
ioj_unreal_output(UI native-ui)
