include_guard(GLOBAL)

option(IOJ_POLICY "Enforce the ioj C++ policy during compilation" ON)
option(IOJ_POLICY_WARNINGS_AS_ERRORS "Treat ioj architecture policy warnings as errors" ON)

add_library(ioj_policy INTERFACE)
add_library(ioj::policy ALIAS ioj_policy)

if(NOT IOJ_POLICY)
  return()
endif()

# Put the configuration contents in the command key for objects, PCHs and compiler caches.
set(policy_config "${PROJECT_SOURCE_DIR}/tools/llvm/policy/restrictions.json")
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

set(policy_argument "-Xclang -plugin-arg-ioj-policy -Xclang")
string(CONCAT policy_flags "-Xclang -add-plugin -Xclang ioj-policy -Wioj-policy"
  " ${policy_argument} \"config=${policy_config}\""
  " ${architecture_severity} -Werror=ioj-naming"
  " ${policy_argument} config-sha256=${policy_config_sha256}"
  " ${policy_argument} \"native-root=${PROJECT_SOURCE_DIR}/ioj\""
  " ${policy_argument} \"generated-root=${CMAKE_BINARY_DIR}/ioj\""
)

block()
  string(APPEND CMAKE_CXX_FLAGS " ${policy_flags}")
  set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
  try_compile(policy_active
    SOURCE_FROM_CONTENT policy.cpp "static_assert(IOJ_NATIVE_POLICY_ACTIVE == 1, \"Inactive ioj-policy plugin\");"
    CMAKE_FLAGS "-DCMAKE_CXX_COMPILER_LAUNCHER:STRING="
    NO_CACHE OUTPUT_VARIABLE output
  )
  if(NOT policy_active)
    message(FATAL_ERROR "IOJ_POLICY=ON requires a working ioj-policy plugin:\n${output}")
  endif()
endblock()

target_compile_options(ioj_policy
  INTERFACE
    "$<${genex_cxx}:SHELL:${policy_flags}>"
)
# Replacing the policy compiler must also rebuild ordinary objects.
target_compile_definitions(ioj_policy
  INTERFACE
    "$<${genex_cxx}:IOJ_POLICY_COMPILER_SHA256=${ioj_CXX_compiler_sha256}>"
)
