include_guard(GLOBAL)

if(CMAKE_SCRIPT_MODE_FILE)
  file(GLOB_RECURSE headers ${patterns})
  list(REMOVE_DUPLICATES headers)
  list(SORT headers)

  set(includes "")
  foreach(header IN LISTS headers)
    string(APPEND includes "#include \"${header}\"\n")
  endforeach()

  set(source "${CMAKE_CURRENT_BINARY_DIR}/${target}_generated_static_checks.cpp")
  file(CONFIGURE OUTPUT "${source}" CONTENT "@includes@" @ONLY)
  return()
endif()

function(ioj_add_generated_static_checks target groups)
  set(patterns "")
  foreach(root IN LISTS ARGN)
    list(APPEND patterns "${root}/*.generated_static_checks.h")
  endforeach()

  set(dependencies "")
  if(NOT IOJ_BEE_BOOTSTRAP)
    foreach(group IN LISTS groups)
      get_target_property(header generate-${group} BEE_HEADER)
      list(APPEND dependencies generate-${group} "${header}")
    endforeach()
  endif()

  # Track removals between builds and discover new checks after generation.
  file(GLOB_RECURSE existing CONFIGURE_DEPENDS ${patterns})
  set(source "${CMAKE_CURRENT_BINARY_DIR}/${target}_generated_static_checks.cpp")
  file(CONFIGURE OUTPUT "${source}.list" CONTENT "@existing@" @ONLY)
  add_custom_command(
    OUTPUT "${source}"
    COMMAND "${CMAKE_COMMAND}" "-Dpatterns=${patterns}" "-Dtarget=${target}"
      -P "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
    DEPENDS ${dependencies} "${CMAKE_CURRENT_FUNCTION_LIST_FILE}" "${source}.list"
    VERBATIM
  )
  target_sources(${target}
    PRIVATE
      "${source}"
  )
  set_source_files_properties("${source}" PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
endfunction()
