function(target_add_supported_compile_options interface_target)
  get_target_property(interface_target_type "${interface_target}" TYPE)
  if(NOT interface_target_type STREQUAL "INTERFACE_LIBRARY")
    message(FATAL_ERROR
      "target_add_supported_compile_options(${interface_target}) requires an interface library.")
  endif()

  if(ARGC LESS 2)
    message(FATAL_ERROR
      "target_add_supported_compile_options(${interface_target}) requires compile options.")
  endif()

  set(options ${ARGN})
  get_target_property(cxx_features ioj::cxx_standard INTERFACE_COMPILE_FEATURES)
  string(REGEX REPLACE "^cxx_std_" "" cxx_standard "${cxx_features}")

  string(CONCAT options_identity
    "${CMAKE_CXX_COMPILER};${CMAKE_CXX_COMPILER_ARG1};${CMAKE_CXX_COMPILER_TARGET};"
    "${CMAKE_CXX_COMPILER_ID};${CMAKE_CXX_COMPILER_VERSION};"
    "${CMAKE_CXX_COMPILER_EXTERNAL_TOOLCHAIN};${CMAKE_SYSROOT};"
    "${CMAKE_CXX_FLAGS};${CMAKE_CXX_STANDARD_INCLUDE_DIRECTORIES};"
    "${CMAKE_TRY_COMPILE_CONFIGURATION};${CMAKE_MSVC_RUNTIME_LIBRARY};"
    "${CMAKE_CXX_COMPILER_FRONTEND_VARIANT};${options};CXX_STANDARD=${cxx_standard}"
  )
  string(TOUPPER "${CMAKE_TRY_COMPILE_CONFIGURATION}" probe_configuration)
  if(NOT probe_configuration)
    set(probe_configuration DEBUG)
  endif()
  string(APPEND options_identity ";${CMAKE_CXX_FLAGS_${probe_configuration}};${CMAKE_AR}")
  string(SHA256 options_hash "${options_identity}")
  set(support_variable "IOJ_SUPPORTED_OPTIONS_${options_hash}")

  if(NOT DEFINED ${support_variable})
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    try_compile(options_compile_succeeded
      SOURCE_FROM_CONTENT supported_options.cpp "int main() { return 0; }"
      COMPILE_DEFINITIONS ${options}
      CXX_STANDARD ${cxx_standard}
      CXX_STANDARD_REQUIRED TRUE
      CXX_EXTENSIONS TRUE
      OUTPUT_VARIABLE options_compile_output
      NO_CACHE
    )

    string(TOLOWER "${options_compile_output}" options_compile_output_lower)
    string(CONCAT unsupported_option_pattern
      "unknown (argument|warning option)|unrecognized command-line option|"
      "ignoring unknown option|command line warning d9002|"
      "argument unused during compilation"
    )

    if(options_compile_succeeded AND
       NOT options_compile_output_lower MATCHES "${unsupported_option_pattern}")
      set(options_supported TRUE)
    else()
      set(options_supported FALSE)
      message(STATUS "Rejected compiler options for ${interface_target}: ${options}")
      message(CONFIGURE_LOG
        "Rejected options for ${interface_target}:\n${options_compile_output}")
    endif()

    set(${support_variable} "${options_supported}" CACHE INTERNAL
      "Whether compiler options for ${interface_target} are supported")
  endif()

  if(${support_variable})
    target_compile_options(${interface_target} INTERFACE ${options})
  endif()
endfunction()
