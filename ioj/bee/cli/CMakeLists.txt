add_executable(bee-executable)
target_sources(bee-executable
  PRIVATE
    main.cpp
)
target_link_libraries(bee-executable
  PRIVATE
    bee
    ioj::warnings
    ioj::codegen_warnings
)
set_target_properties(bee-executable PROPERTIES
  OUTPUT_NAME bee
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<0:>"
)
