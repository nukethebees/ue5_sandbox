if(NOT IOJ_BUILD_DEVELOPER_TOOLS)
  return()
endif()

add_subdirectory(rust)

add_subdirectory(image_lab)

add_custom_target(developer-tools-build
  DEPENDS rust-tool-tests-build image-lab-tests
)

add_custom_target(task-start-build
  DEPENDS native-tests developer-tools-build
)
