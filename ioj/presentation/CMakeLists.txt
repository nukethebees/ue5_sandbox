target_include_directories(ioj-common
  INTERFACE
    include
)
target_sources(ioj-exceptions
  PRIVATE
    src/observer_camera.cpp
)

add_subdirectory(tests)
