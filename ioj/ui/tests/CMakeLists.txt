add_executable(native-ui-tests)
target_sources(native-ui-tests
  PRIVATE
    graph_plot_tests.cpp
    ui_entity_overlay_tests.cpp
    ui_heatmap_2d_tests.cpp
    ui_radar_stacked_bar_tests.cpp
    ui_settings_histogram_tests.cpp
)
target_link_libraries(native-ui-tests
  PRIVATE
    native-ui
    ioj::test_pch
)
ioj_native_test(native-ui-tests native-ui)
