include_guard(GLOBAL)

if(CMAKE_SCRIPT_MODE_FILE)
  cmake_policy(VERSION ${policy_version})
endif()

function(ioj_generate_game_version base_version windows_version output_directory)
  # --long keeps the abbreviated commit available even for a dirty release tag.
  execute_process(
    COMMAND git describe --match "v${base_version}" --long --always --dirty --abbrev=12
    OUTPUT_VARIABLE description OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE status ERROR_QUIET
  )
  if(NOT status STREQUAL "0")
    set(full_version "${base_version}-dev+unknown")
  elseif(description MATCHES "^v[0-9.]+-0-g[0-9a-f]+$")
    set(full_version "${base_version}")
  elseif(description MATCHES "(^|-g)([0-9a-f]+)(-dirty)?$")
    set(full_version "${base_version}-dev+g${CMAKE_MATCH_2}")
    if(CMAKE_MATCH_3)
      string(APPEND full_version ".dirty")
    endif()
  else()
    message(FATAL_ERROR "Unexpected git describe output '${description}'")
  endif()

  foreach(file IN ITEMS game_version.cpp ioj.rc)
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/${file}.in" "${output_directory}/${file}" @ONLY)
  endforeach()
endfunction()

if(CMAKE_SCRIPT_MODE_FILE)
  ioj_generate_game_version("${base_version}" "${windows_version}" "${output_directory}")
  return()
endif()

if(NOT PROJECT_VERSION STREQUAL "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}")
  message(FATAL_ERROR "Expected a major.minor.patch project version, got '${PROJECT_VERSION}'")
endif()
if(PROJECT_VERSION_MAJOR GREATER 65535 OR PROJECT_VERSION_MINOR GREATER 65535 OR PROJECT_VERSION_PATCH GREATER 65535)
  message(FATAL_ERROR "Game version ${PROJECT_VERSION} exceeds the Windows VERSIONINFO range")
endif()

set(IOJ_GAME_VERSION_DIR "${PROJECT_BINARY_DIR}/game-version")
add_custom_target(game-version
  COMMAND "${CMAKE_COMMAND}"
    "-Dpolicy_version=${CMAKE_MINIMUM_REQUIRED_VERSION}"
    "-Dbase_version=${PROJECT_VERSION}"
    "-Dwindows_version=${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0"
    "-Doutput_directory=${IOJ_GAME_VERSION_DIR}"
    -P "${CMAKE_CURRENT_LIST_FILE}"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  BYPRODUCTS
    "${IOJ_GAME_VERSION_DIR}/game_version.cpp"
    "${IOJ_GAME_VERSION_DIR}/ioj.rc"
  COMMENT "Checking the game version"
  VERBATIM
)
