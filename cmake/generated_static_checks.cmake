include_guard(GLOBAL)

function(ioj_add_generated_static_checks target)
  set(patterns "")
  foreach(root IN LISTS ARGN)
    list(APPEND patterns "${root}/*.generated_static_checks.h")
  endforeach()

  file(GLOB_RECURSE headers CONFIGURE_DEPENDS ${patterns})
  list(REMOVE_DUPLICATES headers)
  list(SORT headers)

  set(includes "")
  foreach(header IN LISTS headers)
    string(APPEND includes "#include \"${header}\"\n")
  endforeach()

  set(source "${CMAKE_CURRENT_BINARY_DIR}/${target}_generated_static_checks.cpp")
  file(CONFIGURE OUTPUT "${source}" CONTENT "@includes@" @ONLY)
  if(headers)
    target_sources(${target}
      PRIVATE
        "${source}"
    )
    set_source_files_properties("${source}" PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
  endif()
endfunction()