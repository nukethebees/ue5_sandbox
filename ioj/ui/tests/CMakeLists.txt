add_executable(ioj-ui-tests)
target_sources(ioj-ui-tests
  PRIVATE
    graph_plot_tests.cpp
    ui_entity_overlay_tests.cpp
    ui_heatmap_2d_tests.cpp
    ui_radar_stacked_bar_tests.cpp
    ui_settings_histogram_tests.cpp
)
target_link_libraries(ioj-ui-tests
  PRIVATE
    ioj::test_pch
)
ioj_test(ioj-ui-tests ioj-ui)
