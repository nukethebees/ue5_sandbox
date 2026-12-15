include("${PROJECT_SOURCE_DIR}/cmake/validate_arguments.cmake")

find_program(IOJ_DXC_EXECUTABLE
  NAMES dxc dxc.exe
  REQUIRED
  DOC "Path to the DirectX Shader Compiler"
)

function(sandbox_add_dxc_shader_test)
  cmake_parse_arguments(PARSE_ARGV 0 shader "" "NAME;SOURCE;ENTRY_POINT;PROFILE" "")

  ioj_validate_arguments(shader "sandbox_add_dxc_shader_test" NAME SOURCE PROFILE)

  if(NOT EXISTS "${shader_SOURCE}")
    message(FATAL_ERROR "DXC shader source does not exist: ${shader_SOURCE}")
  endif()

  set(dxc_command
    "${IOJ_DXC_EXECUTABLE}"
    -T "${shader_PROFILE}"
  )
  if(shader_ENTRY_POINT)
    list(APPEND dxc_command -E "${shader_ENTRY_POINT}")
  endif()
  list(APPEND dxc_command
    -DIOJ_STANDALONE_DXC=1
    -I "${sandbox_shaders_root}/Common"
    -WX
    -Fo "${CMAKE_CURRENT_BINARY_DIR}/${shader_NAME}.dxil"
    "${shader_SOURCE}"
  )

  add_test(NAME "${shader_NAME}" COMMAND ${dxc_command})
  set_tests_properties("${shader_NAME}" PROPERTIES
    LABELS "unit;all;ioj;ioj-shader"
  )
endfunction()

set(sandbox_shaders_root "${IOJ_UNREAL_PROJECT_DIR}/Plugins/SandboxShaders/Shaders")
set(space_game_shader_root "${IOJ_UNREAL_PROJECT_DIR}/Plugins/SpaceGame/Shaders/Private")

set(entity_overlay_shader "${space_game_shader_root}/EntityOverlay/EntityOverlay.usf")
sandbox_add_dxc_shader_test(
  NAME entity-overlay-vs-dxc-test
  SOURCE "${entity_overlay_shader}"
  ENTRY_POINT entity_overlay_vs
  PROFILE vs_6_0
)
sandbox_add_dxc_shader_test(
  NAME entity-overlay-ps-dxc-test
  SOURCE "${entity_overlay_shader}"
  ENTRY_POINT entity_overlay_ps
  PROFILE ps_6_0
)

set(nebula_density_shader
  "${sandbox_shaders_root}/Private/Nebula/NebulaDensity.usf"
)
sandbox_add_dxc_shader_test(
  NAME nebula-density-dxc-test
  SOURCE "${nebula_density_shader}"
  ENTRY_POINT generate_nebula_density_cs
  PROFILE cs_6_0
)

set(space_energy_field_shader
  "${sandbox_shaders_root}/Private/SpaceEnergyField/SpaceEnergyField.usf"
)
sandbox_add_dxc_shader_test(
  NAME space-energy-field-dxc-test
  SOURCE "${space_energy_field_shader}"
  ENTRY_POINT render_space_energy_field_cs
  PROFILE cs_6_0
)

set(spark_expansion_shader "${space_game_shader_root}/Sparks/SparkExpansion.usf")
sandbox_add_dxc_shader_test(
  NAME spark-expansion-dxc-test
  SOURCE "${spark_expansion_shader}"
  ENTRY_POINT expand_spark_bursts_cs
  PROFILE cs_6_0
)

set(sandbox_shader_libraries
  Common/ProceduralNoise.ush
  Private/CelestialBackdrop/CelestialBackdrop.ush
  Private/ConstructionSpawn/ConstructionSpawn.ush
  Private/EnergyBeam/EnergyBeam.ush
  Private/EnergyShield/EnergyShield.ush
  Private/EngineExhaust/EngineExhaust.ush
  Private/Nebula/NebulaBackdrop.ush
  Private/Nebula/NebulaCommon.ush
  Private/Nebula/NebulaVolume.ush
  Private/PlanetAtmosphere/PlanetAtmosphere.ush
  Private/RadarDisplay/RadarDisplay.ush
  Private/RaymarchedAnomaly/RaymarchedAnomaly.ush
  Private/ShieldImpact/ShieldImpact.ush
  Private/TacticalScan/TacticalScan.ush
  Private/VertexRipple/VertexRipple.ush
  Private/WarpField/WarpField.ush
)

foreach(shader_library IN LISTS sandbox_shader_libraries)
  get_filename_component(shader_library_name "${shader_library}" NAME_WE)
  string(TOLOWER "${shader_library_name}" shader_library_name)
  string(REPLACE "_" "-" shader_library_name "${shader_library_name}")
  sandbox_add_dxc_shader_test(
    NAME "${shader_library_name}-library-dxc-test"
    SOURCE "${sandbox_shaders_root}/${shader_library}"
    PROFILE lib_6_3
  )
endforeach()
