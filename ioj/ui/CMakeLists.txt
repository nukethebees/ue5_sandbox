target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj
  PRIVATE
    src/entity_overlay.cpp
    src/graph_plot.cpp
    src/heatmap_2d.cpp
    src/histogram.cpp
    src/layout_check.cpp
    src/radar_2d.cpp
    src/radar.cpp
    src/settings_slider.cpp
    src/stacked_bar_chart.cpp
)

add_subdirectory(tests)
