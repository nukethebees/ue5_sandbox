find_program(IOJ_CARGO_EXECUTABLE cargo REQUIRED)
set(cargo_target "${CMAKE_CURRENT_SOURCE_DIR}/target")

add_custom_target(rust-tool-tests-build
  COMMAND "${IOJ_CARGO_EXECUTABLE}" test --locked --no-run
    --package coj --package benchmark-tools
    --target-dir "${cargo_target}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  VERBATIM
)

foreach(package IN ITEMS coj benchmark-tools)
  add_test(NAME ${package}
    COMMAND "${IOJ_CARGO_EXECUTABLE}" test --locked --package "${package}"
      --target-dir "${cargo_target}"
  )
  set_tests_properties(${package} PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    LABELS "developer-tool;rust;${package};unit"
    RESOURCE_LOCK rust-tools
  )
endforeach()
