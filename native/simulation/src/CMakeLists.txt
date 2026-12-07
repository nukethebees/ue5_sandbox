set(simulation_headers
  batch_operations.h
  combat_statistics.h
  damage_queue.h
  deterministic_bias.h
  direct_damage_events.h
  index_span.h
  overlap_handler.h
  profiling.h
  sim_clock.h
  sim_time.h
  step_response.h
)

list(TRANSFORM simulation_headers PREPEND "../include/ioj/sim/")

set(capital_ships_headers
  capital_entity_data.h
)

list(TRANSFORM capital_ships_headers PREPEND "../include/ioj/sim/capital_ships/")

set(collision_headers
  chunk_directory.h
  cell_coords.h
  collision_events.h
  collision_grid.h
  collision_grid_entity_storage.h
  collision_grid_static_storage.h
  collision_types.h
  entity_aabbs.h
  entity_cell_data.h
  entity_overlaps.h
  entity_world_bounds.h
  line_trace_batch.h
  line_traces.h
  spatial_query_manager.h
  trace_hits.h
)

list(TRANSFORM collision_headers PREPEND "../include/ioj/sim/collision/")

set(entities_headers
  entity_death_info.h
  entity_frame_changes.h
  entity_history.h
  entity_id_checks.h
  entity_ledger.h
  entity_life_state.h
  entity_lookup_table.h
  entity_table_operations.h
  entity_tables.h
  entity_type_runs.h
  health_table.h
  team_checks.h
)

list(TRANSFORM entities_headers PREPEND "../include/ioj/sim/entities/")

set(expressions_headers
  condition_manager.h
  expr_compilation_context.h
  expr_evaluation_context.h
  expr_leaves.h
  expr_operators.h
  expr_handle.h
  leaf_data_handle.h
  leaf_index.h
  leaf_data_index.h
  latch_handle.h
  latch_memory.h
  latch_state.h
  timer_handle.h
  timers.h
  timer_ticks.h
)

list(TRANSFORM expressions_headers PREPEND "../include/ioj/sim/expressions/")

set(fighters_headers
  fighter_entity_data.h
  fighter_navigation.h
  fighter_navigation_scratch.h
  navigation_counters.h
  fighter_spawn_queue.h
)

list(TRANSFORM fighters_headers PREPEND "../include/ioj/sim/fighters/")

set(lasers_headers
  laser_entities.h
  laser_spawn_requests.h
)

list(TRANSFORM lasers_headers PREPEND "../include/ioj/sim/lasers/")

set(levels_headers
  simulation_frame_events.h
  level_memory_manager.h
  level_read_access.h
  level_sim.h
  spawn_context.h
  tick_player_ship_state.h
)

list(TRANSFORM levels_headers PREPEND "../include/ioj/sim/levels/")

set(player_headers
  player_spatial_data.h
  flight_response.h
)

list(TRANSFORM player_headers PREPEND "../include/ioj/sim/player/")

set(spinners_headers
  spinner_entity_data.h
)

list(TRANSFORM spinners_headers PREPEND "../include/ioj/sim/spinners/")

set(tasks_headers
  capital_cohesion.h
  defence_planner.h
  entity_force.h
  executor_table.h
  fighter_squads.h
  influence_grid.h
  instruction.h
  instruction_handle.h
  task_allocation_context.h
  task_id.h
  task_manager.h
)

list(TRANSFORM tasks_headers PREPEND "../include/ioj/sim/tasks/")

set(testing_headers
  laser_spawns.h
  level_sim_test_access.h
  spatial_query_manager_test_access.h
)

list(TRANSFORM testing_headers PREPEND "../include/ioj/sim/testing/")

set(turrets_headers
  turret_entity_data.h
)

list(TRANSFORM turrets_headers PREPEND "../include/ioj/sim/turrets/")

target_sources(native-simulation
  PRIVATE
    entities/entity_ledger.cpp
    damage_queue.cpp
    batch_operations.cpp
    beams/sim.cpp
    beams/energy_beams.cpp
    beams/power_collision.cpp
    ../include/ioj/sim/beams/sim.h
    collision/collision_grid_static_storage.cpp
    collision/collision_grid.cpp
    deterministic_bias.cpp
    combat_statistics.cpp
    collision/entity_world_bounds.cpp
    fighters/fighter_navigation.cpp
    levels/level_memory_manager.cpp
    levels/level_read_access.cpp
    levels/level_sim.cpp
    expressions/condition_manager.cpp
    expressions/timers.cpp
    overlap_handler.cpp
    infrastructure/economy.cpp
    ordnance/sim.cpp
    ordnance/platforms.cpp
    infrastructure/entities.cpp
    ../include/ioj/sim/infrastructure/entities.h
    ../include/ioj/sim/ordnance/sim.h
    repair_craft/sim.cpp
    ../include/ioj/sim/repair_craft/sim.h
    ../include/ioj/sim/repair_craft/repair_craft_entity_data.h
    sim_time.cpp
    collision/spatial_query_manager.cpp
    step_response.cpp
    tasks/attack_flank.cpp
    tasks/attack_flank.h
    tasks/capital_cohesion.cpp
    tasks/defence_planner.cpp
    tasks/economic_valuation.cpp
    tasks/economic_valuation.h
    tasks/fighter_squads.cpp
    tasks/influence_grid.cpp
    tasks/task_manager.cpp
    tasks/executor_table.cpp

    ${simulation_headers}
    ${capital_ships_headers}
    ${collision_headers}
    ${entities_headers}
    ${expressions_headers}
    ${fighters_headers}
    ${lasers_headers}
    ${levels_headers}
    ${player_headers}
    ${spinners_headers}
    ${tasks_headers}
    ${testing_headers}
    ${turrets_headers}
)

add_subdirectory(capital_ships)
add_subdirectory(collision)
add_subdirectory(fighters)
add_subdirectory(lasers)
add_subdirectory(levels)
add_subdirectory(memory)
add_subdirectory(player)
add_subdirectory(spinners)
add_subdirectory(turrets)
