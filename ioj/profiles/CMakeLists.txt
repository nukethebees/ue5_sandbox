target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj-exceptions
  PRIVATE
    src/profile.cpp
    src/profile_files.cpp
    src/profile_manager.cpp
    src/progression.cpp
    src/save_game_browser.cpp
)

add_subdirectory(tests)
