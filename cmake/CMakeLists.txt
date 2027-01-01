add_library(ioj-exceptions INTERFACE)
add_library(ioj::exceptions ALIAS ioj-exceptions)
if(IOJ_IS_CLANG_CL)
  target_compile_options(ioj-exceptions
    INTERFACE
      /EHsc
  )
elseif(IOJ_IS_CLANG_GNU)
  target_compile_options(ioj-exceptions
    INTERFACE
      -fexceptions
  )
endif()


add_library(ioj-no-exceptions INTERFACE)
add_library(ioj::no-exceptions ALIAS ioj-no-exceptions)
if(IOJ_IS_CLANG_CL)
  target_compile_options(ioj-no-exceptions
    INTERFACE
      /EHs-c-
  )
elseif(IOJ_IS_CLANG_GNU)
  target_compile_options(ioj-no-exceptions
    INTERFACE
      -fno-exceptions
  )
endif()

add_subdirectory(precompiled_headers)
add_subdirectory(compiler_warnings)
add_subdirectory(sanitizers)
add_subdirectory(clang_tidy)

