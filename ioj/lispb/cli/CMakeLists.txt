add_executable(lispb-executable)
target_sources(lispb-executable
  PRIVATE
    main.cpp
    ../src/source_formatter.cpp
)
target_link_libraries(lispb-executable
  PRIVATE
    lispb
)
set_target_properties(lispb-executable PROPERTIES
  OUTPUT_NAME lispb
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<0:>"
)
ioj_enable_warnings(lispb-executable CODEGEN)
