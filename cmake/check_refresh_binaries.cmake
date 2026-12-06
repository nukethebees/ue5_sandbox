foreach(path IN ITEMS "${editor}" "${editor_module}" "${player}" "${game}")
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR
      "Missing ${path}. Build the Development editor and stage the player once with "
      "cmake --workflow --preset development-staged-game before refreshing saved assets.")
  endif()
endforeach()
