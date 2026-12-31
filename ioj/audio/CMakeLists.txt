target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj-exceptions
  PRIVATE
    src/audio.cpp
)
set_source_files_properties(src/audio.cpp
  TARGET_DIRECTORY ioj
  PROPERTIES
    SKIP_UNITY_BUILD_INCLUSION ON
)
ioj_link_private_libraries(miniaudio)
