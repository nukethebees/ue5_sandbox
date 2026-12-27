# Compile the registration directly into the driver so static-library extraction
# cannot discard its initializer.
set_property(TARGET clang PROPERTY EXPORT_COMPILE_COMMANDS ON)
target_sources(clang
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/PolicyAction.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/PolicyContext.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/PolicyRestrictions.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/RestrictedTypes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SimulationPolicy.cpp"
)
