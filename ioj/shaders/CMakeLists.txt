find_program(IOJ_DXC NAMES dxc REQUIRED)

set(source "${CMAKE_CURRENT_SOURCE_DIR}/render.hlsl")
set(shader "${IOJ_GAME_BIN_DIR}/render.dxil")
add_custom_command(
  OUTPUT "${shader}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${IOJ_GAME_BIN_DIR}"
  COMMAND "${IOJ_DXC}" -T cs_6_0 -E main -WX -Fo "${shader}" "${source}"
  DEPENDS "${source}" traversal.h "${IOJ_DXC}"
  VERBATIM
)
add_custom_target(ioj-shader DEPENDS "${shader}")
