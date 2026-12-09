add_executable(fighter-swarm-load)
target_sources(fighter-swarm-load
  PRIVATE
    fighter_swarm_load.cpp
)
target_include_directories(fighter-swarm-load
  PRIVATE
    ../s7/src
)
target_link_libraries(fighter-swarm-load
  PRIVATE
    native-level-authoring-s7
    sandbox-s7
    psapi
)
ioj_apply_native_abi(fighter-swarm-load)
ioj_enable_warnings(fighter-swarm-load)
ioj_stage_runtime_dependencies(fighter-swarm-load)

add_custom_target(benchmark-fighter-swarm-load
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/compare.py"
          "$<TARGET_FILE:fighter-swarm-load>" "${PROJECT_SOURCE_DIR}/LevelScripts"
          "${PROJECT_SOURCE_DIR}/.local/benchmarks/fighter-swarm-load/comparison.csv"
  DEPENDS fighter-swarm-load
  USES_TERMINAL
  VERBATIM
)
