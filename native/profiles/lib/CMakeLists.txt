add_library(native-profiles STATIC)
target_sources(native-profiles
  PRIVATE
    src/level_score.cpp
    src/profile.cpp
    src/profile_manager.cpp
    src/profile_storage.cpp
    src/progression.cpp
    src/save_browser.cpp
)
target_include_directories(native-profiles
  PUBLIC
    include
)
target_link_libraries(native-profiles
  PUBLIC
    native-levels
    native-core
  PRIVATE
    sandbox-s7
)
ioj_enable_warnings(native-profiles)
ioj_apply_native_abi(native-profiles)
ioj_unreal_output(Profiles native-profiles)
