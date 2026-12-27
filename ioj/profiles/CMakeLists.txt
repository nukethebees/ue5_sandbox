target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj-exceptions
  PRIVATE
    src/level_score.cpp
    src/profile.cpp
    src/profile_manager.cpp
    src/profile_storage.cpp
    src/progression.cpp
    src/save_game_browser.cpp
)

add_subdirectory(tests)
