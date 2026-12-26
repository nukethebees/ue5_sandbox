use super::*;
use serde_json::json;

#[test]
fn fighter_reports_generate_plots_and_survive_rendering_failure() {
    let output = ioj_test_support::temp_dir("fighter report plots");
    let results = [json!({
        "fighter_stress":{"configured_cap":2000,"steady_state_fighters":2000,"lasers_spawned_during_measurement":20},
        "workload":{"measured_ticks":600},
        "timing":{"elapsed_seconds":10,"mean_tick_microseconds":120,"median_tick_microseconds":100,"p95_tick_microseconds":150,"p99_tick_microseconds":180,"ticks_per_second":8333,"realtime_factor":138}
    })];
    write_fighter_reports(output.path(), &results).unwrap();
    assert!(output.path().join("plots/tick-latency.svg").is_file());
    assert!(output.path().join("plots/throughput.svg").is_file());
    let blocked = output.path().join("blocked");
    std::fs::create_dir(&blocked).unwrap();
    std::fs::write(blocked.join("plots"), "occupied").unwrap();
    write_fighter_reports(&blocked, &results).unwrap();
    assert_eq!(
        read_json::<Vec<Value>>(&blocked.join("results.json")).unwrap(),
        results
    );
    assert!(blocked.join("summary.csv").is_file());
}
#[test]
fn fighter_scripts_default_to_both_swarms_and_respect_selection_order() {
    use crate::cli::{Cli, Command};
    use clap::Parser;

    let defaults = fighter_levels(&[]);
    assert_eq!(
        defaults,
        [
            "LevelScripts/FighterSwarmBenchmark/fighters-2000.scm",
            "LevelScripts/FighterSwarmBenchmark/fighters-4000.scm"
        ]
    );
    let cli = Cli::try_parse_from([
        "benchmark-tools",
        "fighter-simulation",
        "--level",
        "b.scm",
        "--level",
        "a.scm",
    ])
    .unwrap();
    let Command::FighterSimulation(options) = cli.command else {
        panic!()
    };
    assert_eq!(fighter_levels(&options.level), ["b.scm", "a.scm"]);
}
#[test]
fn fighter_validation_requires_saturation_and_timing() {
    let mut result = json!({"schema_version":4,"level":{"id":"fighter-scheduling-benchmark"},"workload":{"requested_ticks":600,"completed_ticks":600,"measured_ticks":600,"game_speed":1},
        "fighter_stress":{"enabled":true,"configured_cap":2000,"steady_state_fighters":2000,"minimum_measured_fighters":2000,"maximum_measured_fighters":2000,"fighter_spawns_during_measurement":0,"lasers_spawned_during_measurement":0},
        "timing":{"elapsed_seconds":10,"mean_tick_microseconds":1,"median_tick_microseconds":1,"p95_tick_microseconds":1,"p99_tick_microseconds":1,"ticks_per_second":60,"realtime_factor":1}});
    let mut caps = HashSet::new();
    assert_eq!(
        validate_fighter_result(&result, 600, &mut caps).unwrap(),
        2000
    );
    assert!(validate_fighter_result(&result, 600, &mut caps).is_err());
    caps.clear();
    result["fighter_stress"]["minimum_measured_fighters"] = json!(1999);
    assert!(validate_fighter_result(&result, 600, &mut caps).is_err());
    assert!(validate_fighter_result(&json!({}), 600, &mut caps).is_err());
}
