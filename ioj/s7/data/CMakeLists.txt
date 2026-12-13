add_library(native-s7-data STATIC)
target_sources(native-s7-data
  PRIVATE
    src/ast.cpp
    src/reader.cpp
    src/source_format.cpp
)
target_include_directories(native-s7-data
  PUBLIC
    include
)
target_link_libraries(native-s7-data
  PUBLIC
    native-core-headers
    lispb-form-output
    sandbox::native_defaults
)
ioj_enable_warnings(native-s7-data)
ioj_unreal_output(S7 native-s7-data)
