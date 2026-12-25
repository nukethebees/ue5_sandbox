target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj
  PRIVATE
    src/explosion_check.cpp
)

add_subdirectory(tests)
