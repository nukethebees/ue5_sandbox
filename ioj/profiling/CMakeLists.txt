target_include_directories(ioj-common
  INTERFACE
    include
)

if(IOJ_ENABLE_PROFILING)
  target_compile_definitions(ioj-common
    INTERFACE
      IOJ_WITH_TRACY
  )
  target_link_libraries(ioj-common
    INTERFACE
      Tracy::TracyClient
  )
endif()
