target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj-exceptions
  PRIVATE
    s7/src/type_reader.cpp
    s7/src/settings_parser.cpp
    s7/src/level_parser.cpp
    s7/src/level_processing.cpp
    s7/src/campaign_parser.cpp
    src/identifiers.cpp
    src/definition_catalog.cpp
    s7/src/player_settings.cpp
    s7/src/game_configuration.cpp
    s7/src/level_definition_writer.cpp
    s7/src/definition_reader.cpp
)

add_subdirectory(tests)
if(WIN32 AND CMAKE_BUILD_TYPE STREQUAL "Release")
  add_subdirectory(benchmarks EXCLUDE_FROM_ALL)
endif()
