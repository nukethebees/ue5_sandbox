include_guard(GLOBAL)

set(IOJ_POLICY AUTO CACHE STRING "Enforce the ioj C++ policy during compilation (OFF, AUTO, ON)")
option(IOJ_POLICY_WARNINGS_AS_ERRORS "Treat ioj architecture policy warnings as errors" ON)
set_property(CACHE IOJ_POLICY PROPERTY STRINGS OFF AUTO ON)
if(NOT IOJ_POLICY MATCHES "^(OFF|AUTO|ON)$")
  message(FATAL_ERROR "IOJ_POLICY must be OFF, AUTO or ON (received '${IOJ_POLICY}').")
endif()

add_library(ioj_policy INTERFACE)
add_library(ioj::policy ALIAS ioj_policy)

set(IOJ_POLICY_AVAILABLE FALSE)
if(IOJ_POLICY STREQUAL "OFF")
  return()
endif()

get_filename_component(policy_config "${CMAKE_CURRENT_LIST_DIR}/../tools/llvm/policy/restrictions.json" ABSOLUTE)
set(policy_argument "-Xclang -plugin-arg-ioj-policy -Xclang")
string(CONCAT policy_activation "-Xclang -add-plugin -Xclang ioj-policy -Wioj-policy"
  " ${policy_argument} \"config=${policy_config}\""
)

function(ioj_probe_policy)
  set(probes "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/tests/ioj_policy")
  string(APPEND CMAKE_CXX_FLAGS " ${policy_activation} -Werror=ioj-architecture ${policy_argument} \"native-root=${probes}\"")
  set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
  try_compile(compliant SOURCES "${probes}/compliant.cpp" NO_CACHE OUTPUT_VARIABLE output
    CMAKE_FLAGS "-DCMAKE_CXX_COMPILER_LAUNCHER:STRING="
  )
  if(NOT compliant)
    if(output MATCHES "unable to find plugin 'ioj-policy'")
      return()
    endif()
    message(FATAL_ERROR "Ioj policy rejected the compliant capability probe:\n${output}")
  endif()

  string(APPEND CMAKE_CXX_FLAGS " -Werror=ioj-naming")
  try_compile(accepted_violation SOURCES "${probes}/violation.cpp" NO_CACHE OUTPUT_VARIABLE output
    CMAKE_FLAGS "-DCMAKE_CXX_COMPILER_LAUNCHER:STRING="
  )
  if(accepted_violation OR NOT output MATCHES "-Wioj-bool-member\\]" OR
     NOT output MATCHES "-Wioj-snake-case\\]")
    message(FATAL_ERROR "Ioj policy failed its first-party enforcement probe:\n${output}")
  endif()
  set(IOJ_POLICY_AVAILABLE TRUE PARENT_SCOPE)
endfunction()

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  ioj_probe_policy()
endif()
if(NOT IOJ_POLICY_AVAILABLE)
  if(IOJ_POLICY STREQUAL "ON")
    message(FATAL_ERROR "IOJ_POLICY=ON requires a compiler with the ioj-policy plugin.")
  endif()
  message(STATUS "Ioj C++ policy unavailable in the selected compiler (IOJ_POLICY=AUTO)")
  return()
endif()

# Put the configuration contents in the command key for objects, PCHs and compiler caches.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${policy_config}")
file(SHA256 "${policy_config}" policy_config_sha256)

if(CMAKE_PCH_PROLOGUE STREQUAL "#pragma clang system_header")
  # A failed clang-cl PCH build can leave its object behind. Track the digest
  # as a file dependency so restoring the last successful command rebuilds it.
  set(policy_header "${CMAKE_CURRENT_BINARY_DIR}/ioj_policy_config.h")
  file(GENERATE OUTPUT "${policy_header}" CONTENT "// IOJ policy SHA-256: ${policy_config_sha256}\n")

  # Keep first-party headers included by CMake's PCH wrapper visible to policy.
  string(CONCAT CMAKE_PCH_PROLOGUE
    "#ifdef IOJ_NATIVE_POLICY_ACTIVE\n#include \"${policy_header}\"\n"
    "#else\n${CMAKE_PCH_PROLOGUE}\n#endif"
  )
endif()
if(IOJ_POLICY_WARNINGS_AS_ERRORS)
  set(architecture_severity -Werror=ioj-architecture)
else()
  set(architecture_severity -Wno-error=ioj-architecture)
endif()

string(CONCAT policy_flags "${policy_activation} ${architecture_severity} -Werror=ioj-naming"
  " ${policy_argument} config-sha256=${policy_config_sha256}"
  " ${policy_argument} \"native-root=${PROJECT_SOURCE_DIR}/ioj\""
  " ${policy_argument} \"generated-root=${CMAKE_BINARY_DIR}/ioj\""
)
target_compile_options(ioj_policy
  INTERFACE
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:${policy_flags}>"
)
# Replacing the policy compiler must also rebuild ordinary objects.
target_compile_definitions(ioj_policy
  INTERFACE
    "$<$<COMPILE_LANGUAGE:CXX>:IOJ_POLICY_COMPILER_SHA256=${ioj_CXX_compiler_sha256}>"
)
message(STATUS "Ioj C++ policy enabled")
