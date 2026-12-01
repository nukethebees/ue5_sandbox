if(NOT IOJ_BUILD_DEVELOPER_TOOLS)
  return()
endif()

add_subdirectory(rust)

add_custom_target(developer-tools-build
  DEPENDS rust-tool-tests-build
)

add_custom_target(task-start-build
  DEPENDS native-tests developer-tools-build
)
