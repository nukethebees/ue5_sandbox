use crate::cli::{FighterOptions, FrameMemoryOptions, SimulationOptions};
use crate::revision::{self, Revisions};
use crate::support::*;
use serde_json::Value;
use std::collections::HashSet;
use std::path::Path;

pub fn prepare_comparison(
    baseline: &Revisions,
    explicit_candidate: Option<&Revisions>,
) -> Result<()> {
    let root = &baseline.candidate.root;
    let candidate = explicit_candidate.map_or(&baseline.candidate, |input| &input.baseline);
    let same_worktree = revision::paths_equal(&candidate.root, &baseline.baseline.root);
    let candidate_owned =
        explicit_candidate.is_some_and(|input| input.owned) || (same_worktree && baseline.owned);
    prepare_revision(root, &candidate.root, candidate_owned)?;
    if !same_worktree {
        prepare_revision(root, &baseline.baseline.root, baseline.owned)?;
    }
    Ok(())
}

fn prepare_revision(root: &Path, target: &Path, owned: bool) -> Result<()> {
    if owned || revision::paths_equal(root, target) {
        // Historical revisions use their own pinned ioj submodules.
        let tree = revision::run_git_capture(
            target,
            &["ls-tree", "-r", "-z", "HEAD", "--", "ioj/third_party"],
        )?;
        let modules: Vec<_> = tree
            .split('\0')
            .filter(|entry| entry.starts_with("160000 "))
            .filter_map(|entry| entry.split_once('\t').map(|(_, path)| path))
            .collect();
        if !modules.is_empty() {
            revision::initialize_submodules(target, owned.then_some(root), Some(&modules))?;
        }
    }
    run_process_inherited(target, "cmake", &["--preset", "ioj-benchmark"])?;
    run_process_inherited(
        target,
        "cmake",
        &["--build", "--preset", "frame-memory-level-benchmark"],
    )
}

pub fn run_simulation_benchmark(root: &Path, args: &SimulationOptions) -> Result<String> {
    let build = args.build_preset.as_str();
    let configure = match build {
        "ioj-headless" | "frame-memory-level-benchmark" => "ioj-benchmark",
        _ => build,
    };
    if !args.skip_build {
        run_process_inherited(root, "cmake", &["--preset", configure])?;
        run_process_inherited(root, "cmake", &["--build", "--preset", build])?;
    }
    let executable = root
        .join("out/build")
        .join(configure)
        .join("bin/ioj-headless.exe");
    capture_simulation_output(root, &executable, &["benchmark"], args, None)
}

pub fn run_revision_workload(
    root: &Path,
    args: &SimulationOptions,
    directory: Option<&Path>,
) -> Result<String> {
    let driver = root.join("out/build/ioj-benchmark/rust-tools/release/benchmark-tools.exe");
    capture_simulation_output(
        root,
        &driver,
        &["ioj-simulation", "--skip-build"],
        args,
        directory,
    )
}

fn capture_simulation_output(
    root: &Path,
    executable: &Path,
    command_prefix: &[&str],
    parsed: &SimulationOptions,
    directory: Option<&Path>,
) -> Result<String> {
    let level = resolve_absolute_path(&std::env::current_dir()?, &parsed.level)?;
    if !level.is_file() {
        return Err(format!("The level path does not exist: '{}'.", level.display()).into());
    }
    let seconds = parsed.seconds;
    let speed = parsed.game_speed;
    let warmup = parsed.warmup_seconds;
    let timeout = parsed.saturation_timeout_seconds;
    let mut command = vec![
        "--level".into(),
        level.to_string_lossy().into_owned(),
        "--seconds".into(),
        seconds.to_string(),
        "--game-speed".into(),
        speed.to_string(),
    ];

    if parsed.fighter_stress {
        command.extend([
            "--fighter-stress".into(),
            "--warmup-seconds".into(),
            warmup.to_string(),
            "--saturation-timeout-seconds".into(),
            timeout.to_string(),
        ]);
    }
    let result = capture_process_output(
        std::process::Command::new(executable)
            .args(command_prefix)
            .args(&command)
            .current_dir(root),
    )?;
    if let Some(directory) = directory {
        write_text(&directory.join("stdout.jsonl"), &result.stdout)?;
        write_text(&directory.join("stderr.log"), &result.stderr)?;
    }
    let result = require_process_success(result)?;
    eprint!("{}", String::from_utf8_lossy(&result.stderr));
    Ok(String::from_utf8_lossy(&result.stdout).into_owned())
}

pub fn fighter_levels(levels: &[String]) -> Vec<String> {
    if levels.is_empty() {
        vec![
            "LevelScripts/FighterSwarmBenchmark/fighters-2000.scm".into(),
            "LevelScripts/FighterSwarmBenchmark/fighters-4000.scm".into(),
        ]
    } else {
        levels.to_vec()
    }
}

pub fn single_result(output: &str) -> Result<Value> {
    let [result] = parse_json_lines(output)?
        .try_into()
        .map_err(|_: Vec<Value>| "Expected one ioj simulation benchmark JSON result.")?;
    Ok(result)
}

pub fn run_fighter_benchmark(root: &Path, parsed: &FighterOptions) -> Result<()> {
    let seconds = parsed.seconds;
    let default_output = format!(
        ".local/benchmarks/fighter-simulation/{}",
        chrono::Local::now().format("%Y%m%d-%H%M%S")
    );
    let output = resolve_absolute_path(
        root,
        parsed
            .output_dir
            .as_deref()
            .unwrap_or(Path::new(&default_output)),
    )?;
    let mut results = Vec::new();
    let mut caps = HashSet::new();
    for level in fighter_levels(&parsed.level) {
        let command = SimulationOptions {
            level: root.join(level),
            seconds,
            game_speed: 1,
            fighter_stress: true,
            warmup_seconds: parsed.warmup_seconds,
            saturation_timeout_seconds: parsed.saturation_timeout_seconds,
            build_preset: "ioj-headless".into(),
            skip_build: parsed.skip_build || !results.is_empty(),
        };
        let result = single_result(&run_simulation_benchmark(root, &command)?)?;
        validate_fighter_result(&result, (seconds * 60.0).ceil() as u64, &mut caps)?;
        results.push(result);
    }
    write_fighter_reports(&output, &results)
}

fn write_fighter_reports(output: &Path, results: &[Value]) -> Result<()> {
    let mut rows = vec![
        [
            "fighter_cap",
            "steady_state_fighters",
            "measured_ticks",
            "elapsed_seconds",
            "mean_tick_us",
            "median_tick_us",
            "p95_tick_us",
            "p99_tick_us",
            "ticks_per_second",
            "realtime_factor",
            "lasers_spawned",
        ]
        .map(str::to_owned)
        .to_vec(),
    ];
    for result in results {
        let mut row = Vec::new();
        for pointer in [
            "/fighter_stress/configured_cap",
            "/fighter_stress/steady_state_fighters",
            "/workload/measured_ticks",
            "/timing/elapsed_seconds",
            "/timing/mean_tick_microseconds",
            "/timing/median_tick_microseconds",
            "/timing/p95_tick_microseconds",
            "/timing/p99_tick_microseconds",
            "/timing/ticks_per_second",
            "/timing/realtime_factor",
            "/fighter_stress/lasers_spawned_during_measurement",
        ] {
            row.push(
                result
                    .pointer(pointer)
                    .ok_or("Missing summary field")?
                    .to_string(),
            );
        }
        rows.push(row);
    }
    write_json(&output.join("results.json"), &results)?;
    write_csv(&output.join("summary.csv"), &rows)?;
    crate::plots::automatic(|| {
        crate::plots::plot_fighters(&serde_json::to_value(&results)?, &output.join("plots"))
    });
    println!("Results written to {}", output.display());
    Ok(())
}

pub fn validate_simulation_result(value: &Value, ticks: u64, speed: u32) -> Result<()> {
    if value["schema_version"] != 3
        || value["workload"]["requested_ticks"] != ticks
        || value["workload"]["completed_ticks"] != ticks
        || value["workload"]["measured_ticks"] != ticks
        || value["workload"]["game_speed"] != speed
        || value["memory"]["frame_overflow_count"] != 0
    {
        return Err("Unsupported or incomplete ioj benchmark result.".into());
    }
    Ok(())
}

pub fn validate_fighter_result(result: &Value, ticks: u64, caps: &mut HashSet<u32>) -> Result<u32> {
    let cap = result["fighter_stress"]["configured_cap"]
        .as_u64()
        .and_then(|n| u32::try_from(n).ok())
        .filter(|&n| n > 0)
        .ok_or("Missing or invalid authored fighter cap.")?;
    validate_simulation_result(result, ticks, 1)?;
    let valid = result["level"]["id"] == "fighter-scheduling-benchmark"
        && result["fighter_stress"]["enabled"] == true
        && [
            "steady_state_fighters",
            "minimum_measured_fighters",
            "maximum_measured_fighters",
        ]
        .iter()
        .all(|key| result["fighter_stress"][key].as_u64() == Some(cap.into()))
        && result["fighter_stress"]["fighter_spawns_during_measurement"].as_u64() == Some(0);
    if !valid {
        return Err(format!("Fighter benchmark validation failed for cap {cap}.").into());
    }
    for metric in [
        "elapsed_seconds",
        "mean_tick_microseconds",
        "median_tick_microseconds",
        "p95_tick_microseconds",
        "p99_tick_microseconds",
        "ticks_per_second",
        "realtime_factor",
    ] {
        read_finite_number(result, &format!("/timing/{metric}"))?;
    }
    if !caps.insert(cap) {
        return Err(format!("Duplicate fighter population {cap}.").into());
    }
    Ok(cap)
}

pub fn run_frame_memory_benchmark(root: &Path, parsed: &FrameMemoryOptions) -> Result<()> {
    let mut command = frame_memory_options(root, parsed.seconds);
    command.skip_build = parsed.skip_build;
    let result = single_result(&run_simulation_benchmark(root, &command)?)?;
    validate_frame_memory_result(&result)?;
    println!("{result}");
    Ok(())
}

pub fn frame_memory_options(root: &Path, seconds: f64) -> SimulationOptions {
    SimulationOptions {
        level: root.join("LevelScripts/Batch_benchmark/Batch_benchmark.scm"),
        seconds,
        game_speed: 100,
        build_preset: "frame-memory-level-benchmark".into(),
        fighter_stress: false,
        warmup_seconds: 5.0,
        saturation_timeout_seconds: 60.0,
        skip_build: false,
    }
}

pub fn validate_frame_memory_result(result: &Value) -> Result<()> {
    let requested = result["workload"]["requested_ticks"]
        .as_u64()
        .ok_or("Missing requested_ticks")?;
    if result["level"]["id"] != "batch-benchmark"
        || result["workload"]["completed_ticks"].as_u64() != Some(requested)
        || result["workload"]["game_speed"].as_u64() != Some(100)
        || result["workload"]["advance_calls"].as_u64() != Some(requested)
        || result["memory"]["frame_overflow_count"].as_u64() != Some(0)
        || read_finite_number(result, "/memory/frame_peak_claimed_bytes")? <= 0.0
        || read_finite_number(result, "/final_state/peak_fighters")? <= 0.0
    {
        return Err("Frame-memory benchmark validation failed.".into());
    }
    Ok(())
}

#[cfg(test)]
#[path = "../tests/ioj/mod.rs"]
mod tests;
