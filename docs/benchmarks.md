# Benchmarks

Run from the repository root in PowerShell 7. Replace angle-bracketed placeholders with your own values.

## Build and discover

Set `$build = "$env:IOJ_ROOT/build/$(Split-Path -Leaf $PWD)/custom-renderer"` for this checkout.

| Action | Command |
|---|---|
| Configure the driver build | `cmake --preset ioj` |
| Build the driver | `cmake --build --preset ioj --target benchmark-tools-host` |
| Set the driver path | `$driver = "$build/ioj/rust-tools/release/benchmark-tools.exe"` |
| List commands | `& $driver --help` |
| Show options for a command | `& $driver compare --help` |

## Run one workload

| Action | Command |
|---|---|
| Measure fighter tick time | `& $driver fighter-simulation` |
| Run a scripted level | `& $driver ioj-simulation --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 20` |

## Compare revisions

| Action | Command |
|---|---|
| Prepare the current checkout and `dev` | `& $driver compare --baseline dev --prepare-only` |
| Compare fighters using the printed baseline path | `& $driver compare --baseline dev --skip-build --baseline-worktree '<printed-baseline>'` |
| Regenerate comparison plots | `& $driver plot --kind comparison --input <run>/comparison.json --output-dir <run>/plots` |

For two commits, add `--candidate <ref>` to both `compare` commands and `--candidate-worktree <printed-candidate>` to the second. Open `comparison.md` in the reported run directory.

Repeat `--level` per fighter script in `fighter-simulation` or `compare`. Fighter comparisons require identical scripts and `swarm.scm` in both revisions. For another level, add `--workload ioj-simulation --level <path>` to both `compare` commands.

## Native benchmarks

| Action | Command |
|---|---|
| Configure Release | `cmake --preset ioj-benchmark` |
| Build the core benchmarks | `cmake --build "$build/ioj-benchmark" --target ioj-core-benchmarks` |
| Set the executable path | `$bench = "$build/ioj-benchmark/ioj/core/benchmarks/ioj-core-benchmarks.exe"` |
| List cases | `& $bench --benchmark_list_tests=true` |
| Dry-run a selection | `& $bench --benchmark_filter='^virtual_array/multi_column/' --benchmark_dry_run=true` |
| Create the output directory | `New-Item -ItemType Directory -Force .local/benchmarks` |
| Measure and save JSON | `& $bench --benchmark_filter='^virtual_array/multi_column/' --benchmark_out=.local/benchmarks/core.json` |
| Compare fighter loading | `cmake --build "$build/ioj-benchmark" --target benchmark-fighter-swarm-load` |

Fighter loading writes timings and peak memory to `.local/benchmarks/fighter-swarm-load/comparison.csv`.

## Game and profiling

| Action | Command |
|---|---|
| Build the standalone runner | `cmake --workflow --preset ioj-headless` |
| Measure a headless level | `& "$build/ioj-benchmark/bin/ioj-headless.exe" benchmark --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 20` |
| Find the measured interval in Tracy | `& $driver tracy-report --trace .local/benchmarks/run.tracy --filter 'Benchmark measured ticks'` |

Game runs use simulated seconds and print JSON. To capture a trace, append `--wait-for-profiler 60` to the headless command, connect Tracy Profiler and save `.local/benchmarks/run.tracy`.

`tracy-report` requires a matching `tracy-csvexport` on `PATH`. Use `--from-seconds` and `--to-seconds` to narrow a subsystem report.
