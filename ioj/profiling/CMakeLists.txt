target_include_directories(ioj
  PUBLIC
    include
)

if(IOJ_WITH_TRACY)
  target_sources(TracyClient
    PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}/src/memory.cpp"
  )
  target_compile_features(TracyClient PRIVATE cxx_std_23)
  target_include_directories(TracyClient PRIVATE include)
  target_link_libraries(TracyClient PRIVATE ioj_no_rtti)
  target_compile_definitions(TracyClient PRIVATE IOJ_TRACY_MEMORY_EXPORTS)
  target_compile_definitions(ioj PUBLIC IOJ_WITH_TRACY)
  target_link_libraries(ioj PUBLIC Tracy::TracyClient)
endif()
