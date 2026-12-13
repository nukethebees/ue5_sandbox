include(target_policy.cmake)

add_library(native-simulation STATIC)

target_sources(native-simulation
  PRIVATE
    src/entities/entity_ledger.cpp
    src/damage_queue.cpp
    src/batch_operations.cpp
    src/collision/collision_grid_static_storage.cpp
    src/collision/collision_grid.cpp
    src/deterministic_bias.cpp
    src/combat_statistics.cpp
    src/collision/entity_world_bounds.cpp
    src/fighters/fighter_navigation.cpp
    src/levels/level_memory_manager.cpp
    src/levels/level_read_access.cpp
    src/levels/level_sim.cpp
    src/expressions/condition_manager.cpp
    src/expressions/timers.cpp
    src/overlap_handler.cpp
    src/explosions.cpp
    src/missiles.cpp
    src/mines.cpp
    src/sim_time.cpp
    src/collision/spatial_query_manager.cpp
    src/step_response.cpp
    src/tasks/task_manager.cpp
    src/tasks/executor_table.cpp
    src/capital_ships/sim.cpp
    src/collision/grid_traversal.cpp
    src/collision/collision_system.cpp
    src/collision/collision_uniform_grid.cpp
    src/fighters/runtime_config.cpp
    src/fighters/sim.cpp
    src/lasers/sim.cpp
    src/levels/level_compilation.cpp
    src/levels/level_event_manager.cpp
    src/levels/level_spawn_manager.cpp
    src/levels/simulation_settings.cpp
    src/levels/level_simulation_builder.cpp
    src/memory/game_memory.cpp
    src/player/sim.cpp
    src/turrets/sim.cpp
)

ioj_apply_native_abi(native-simulation)
target_include_directories(native-simulation
  PUBLIC
    include
)
ioj_enable_warnings(native-simulation)

target_link_libraries(native-simulation
  PUBLIC
    sandbox::native_defaults
    native-core
    native-levels
    sandbox::profiling-api
  PRIVATE
    ioj::core_pch
    sandbox::profiling
    "$<$<BOOL:${IOJ_WITH_UNREAL}>:ioj::unreal_avx2>"
)
set_target_properties(native-simulation PROPERTIES
  OUTPUT_NAME SandboxNativeSimulation
)

if(IOJ_WITH_UNREAL)
  set_target_properties(native-simulation PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY
      "${IOJ_NATIVE_OUTPUT_ROOT}/Simulation/${IOJ_NATIVE_TOOLCHAIN}/${UE_PLATFORM}/${UE_CONFIGURATION}"
  )
endif()

add_subdirectory(tests)
