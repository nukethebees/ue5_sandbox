set(material_directory "${IOJ_UNREAL_PROJECT_DIR}/Intermediate/MaterialGen")
function(add_material_ir target artifact)
  set(output "${material_directory}/${artifact}.smat")
  set(depfile "${PROJECT_BINARY_DIR}/${artifact}.smat.d")
  add_custom_command(
    OUTPUT "${output}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${material_directory}"
    COMMAND "$<TARGET_FILE:lispb-executable>" "${PROJECT_SOURCE_DIR}/lispb/project.lispb"
      --compile "${target}" --build-root "${CMAKE_BINARY_DIR}" --depfile "${depfile}"
    DEPENDS lispb-executable "${PROJECT_SOURCE_DIR}/lispb/project.lispb"
    DEPFILE "${depfile}"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "Compiling ${artifact} material IR"
    VERBATIM
  )
  if(ARGV2 STREQUAL "standalone")
    add_custom_target(compile-${target} DEPENDS "${output}")
  else()
    set(migrated_artifacts ${migrated_artifacts} "${output}" PARENT_SCOPE)
  endif()
endfunction()

add_material_ir(ui-glow-material UiGlowComposite standalone)
add_material_ir(world-soft-target-material SoftTargetWorld standalone)
add_material_ir(space-dust-material SpaceDust standalone)
add_material_ir(radar-display-material RadarDisplay)
add_material_ir(energy-shield-material EnergyShield)
add_material_ir(space-energy-field-material SpaceEnergyField)
add_material_ir(glowing-cross-material GlowingCross)
add_material_ir(vertex-ripple-material VertexRipple)
add_material_ir(construction-spawn-material ConstructionSpawn)
add_material_ir(planet-atmosphere-material PlanetAtmosphere)
add_material_ir(planet-surface-material PlanetSurface)
add_material_ir(tactical-scan-material TacticalScan)
add_material_ir(celestial-analytic-material CelestialAnalytic)

add_custom_target(compile-migrated-materials DEPENDS ${migrated_artifacts})
lispb_add_manifest_target(validate-ui-glow-material validate ui-glow-material)
lispb_add_manifest_target(validate-world-soft-target-material validate world-soft-target-material)
set(UI_GLOW_MATERIAL_ARTIFACT "${material_directory}/UiGlowComposite.smat" PARENT_SCOPE)
