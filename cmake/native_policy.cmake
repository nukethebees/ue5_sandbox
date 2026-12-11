include_guard(GLOBAL)

set(IOJ_NATIVE_POLICY AUTO CACHE STRING "Enforce the native C++ policy during compilation (OFF, AUTO, ON)")
option(IOJ_NATIVE_POLICY_WARNINGS_AS_ERRORS "Treat native architecture policy warnings as errors" ON)
set_property(CACHE IOJ_NATIVE_POLICY PROPERTY STRINGS OFF AUTO ON)
if(NOT IOJ_NATIVE_POLICY MATCHES "^(OFF|AUTO|ON)$")
  message(FATAL_ERROR "IOJ_NATIVE_POLICY must be OFF, AUTO or ON (received '${IOJ_NATIVE_POLICY}').")
endif()

add_library(ioj_native_policy INTERFACE)
add_library(ioj::native_policy ALIAS ioj_native_policy)

set(IOJ_NATIVE_POLICY_AVAILABLE FALSE)
if(IOJ_NATIVE_POLICY STREQUAL "OFF")
  return()
endif()

set(policy_activation "-Xclang -add-plugin -Xclang ioj-policy -Wioj-policy -Wno-error=ioj-simulation")
set(policy_argument "-Xclang -plugin-arg-ioj-policy -Xclang")
function(ioj_probe_native_policy)
  set(probes "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/tests/native_policy")
  string(APPEND CMAKE_CXX_FLAGS " ${policy_activation} -Werror=ioj-architecture ${policy_argument} \"native-root=${probes}\"")
  set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
  try_compile(compliant SOURCES "${probes}/compliant.cpp" NO_CACHE OUTPUT_VARIABLE output
    CMAKE_FLAGS "-DCMAKE_CXX_COMPILER_LAUNCHER:STRING="
  )
  if(NOT compliant)
    if(output MATCHES "unable to find plugin 'ioj-policy'")
      return()
    endif()
    message(FATAL_ERROR "Native policy rejected the compliant capability probe:\n${output}")
  endif()

  string(APPEND CMAKE_CXX_FLAGS " -Werror=ioj-naming")
  try_compile(accepted_violation SOURCES "${probes}/violation.cpp" NO_CACHE OUTPUT_VARIABLE output
    CMAKE_FLAGS "-DCMAKE_CXX_COMPILER_LAUNCHER:STRING="
  )
  if(accepted_violation OR NOT output MATCHES "-Wioj-bool-member\\]" OR
     NOT output MATCHES "-Wioj-snake-case\\]")
    message(FATAL_ERROR "Native policy failed its first-party enforcement probe:\n${output}")
  endif()
  set(IOJ_NATIVE_POLICY_AVAILABLE TRUE PARENT_SCOPE)
endfunction()

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  ioj_probe_native_policy()
endif()
if(NOT IOJ_NATIVE_POLICY_AVAILABLE)
  if(IOJ_NATIVE_POLICY STREQUAL "ON")
    message(FATAL_ERROR "IOJ_NATIVE_POLICY=ON requires a compiler with the ioj-policy plugin.")
  endif()
  message(STATUS "Native C++ policy unavailable in the selected compiler (IOJ_NATIVE_POLICY=AUTO)")
  return()
endif()

if(CMAKE_PCH_PROLOGUE STREQUAL "#pragma clang system_header")
  # Keep first-party headers included by CMake's PCH wrapper visible to policy.
  set(CMAKE_PCH_PROLOGUE "#ifndef IOJ_NATIVE_POLICY_ACTIVE\n${CMAKE_PCH_PROLOGUE}\n#endif")
endif()
if(IOJ_NATIVE_POLICY_WARNINGS_AS_ERRORS)
  set(architecture_severity -Werror=ioj-architecture)
else()
  set(architecture_severity -Wno-error=ioj-architecture)
endif()
string(CONCAT policy_flags "${policy_activation} ${architecture_severity} -Werror=ioj-naming"
  " ${policy_argument} \"native-root=${PROJECT_SOURCE_DIR}/native\""
  " ${policy_argument} \"generated-root=${CMAKE_BINARY_DIR}/native\""
)
target_compile_options(ioj_native_policy
  INTERFACE
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:${policy_flags}>"
)
# Replacing the policy compiler must also rebuild ordinary objects.
target_compile_definitions(ioj_native_policy
  INTERFACE
    "$<$<COMPILE_LANGUAGE:CXX>:IOJ_POLICY_COMPILER_SHA256=${ioj_CXX_compiler_sha256}>"
)
message(STATUS "Native C++ policy enabled")
