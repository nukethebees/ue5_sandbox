# Benchmarks

Build the revision-local driver with `cmake --build --preset ioj --target benchmark-tools-host`.

Build first. Keep all measurement runs within three minutes and avoid competing workloads. Warm up before sampling. Results go under `.local/benchmarks/`.

## VirtualArray

Build the Release target and list its 116 VirtualArray and vector cases from the repository root.

```powershell
cmake --preset ioj-benchmark
cmake --build out/build/ioj-benchmark --target ioj-core-benchmarks
$bench = './out/build/ioj-benchmark/ioj/core/benchmarks/ioj-core-benchmarks.exe'
& $bench --benchmark_list_tests=true --benchmark_filter='^virtual_array/'
```

The **everyday subset** runs 20 cases across both containers. It covers single-column incremental growth of both types at 100,000 and 1,000,000 elements, incremental and reserved growth of 32 float or 6 Component columns at 100,000 rows, and float span copy at 100,000 elements with both preparation states.

```powershell
$daily = '^virtual_array/(single_column/growth/incremental/.*/elements:(100000|1000000)/|multi_column/growth/.*/(float/columns:32|Component/columns:6)/|single_column/bulk/span_copy/[^/]+/float/)'
$timing = '--benchmark_min_time=0.03s', '--benchmark_repetitions=5', '--benchmark_enable_random_interleaving=true'
& $bench --benchmark_filter=$daily --benchmark_dry_run=true
& $bench --benchmark_filter=$daily @timing
& $bench --benchmark_filter='^virtual_array/multi_column/growth/' @timing
```

Replace the filter to select a different group. Include the slashes around `pre_touched` to exclude `not_pre_touched`.

| Selection | Filter | Cases |
| --- | --- | ---: |
| Single-column growth | `^virtual_array/single_column/growth/` | 24 |
| Multi-column growth | `^virtual_array/multi_column/growth/` | 16 |
| Bulk insertion | `^virtual_array/single_column/bulk/` | 52 |
| Reserve and destroy | `^virtual_array/single_column/allocation/` | 8 |
| Sequential access | `^virtual_array/single_column/sequential/` | 16 |
| Pre-touched destinations | `^virtual_array/.*/pre_touched/` | 26 |
| Component growth | `^virtual_array/.*/growth/.*/Component/` | 20 |
| One million elements | `^virtual_array/.*/elements:1000000/` | 20 |

To save a round from a clean, freshly built revision, run the following block in place of the timed command. Repeat the block for five rounds to collect 25 observations per case.

```powershell
$revision = git rev-parse --short HEAD
$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$directory = '.local/benchmarks/virtual-array/runs'
New-Item -ItemType Directory -Force -Path $directory
$output = "$directory/$revision-$timestamp.json"
& $bench --benchmark_filter=$daily @timing --benchmark_out=$output --benchmark_out_format=json
```

### Reading historical results

Match the container, type, counts, preparation and timed work before comparing results. Single-column names omit `columns:1`. Multi-column names use `rows` for the old per-column `elements` count.

| Previous operation | Current group and timing |
| --- | --- |
| `incremental`, `reserved`, `multi_incremental`, `multi_reserved` | `single_column/growth` or `multi_column/growth` includes construction, optional reservation, row-wise insertion and destruction. |
| `reserve`, `destroy` | `single_column/allocation` isolates reservation of empty storage or destruction of populated storage. Reserve now uses one pause per batch for cleanup and reconstruction. |
| `read`, `read_write` | `single_column/sequential` sums or increments every float in previously populated storage. |
| `preallocated_append` | Use `single_column/bulk/calculated_append` with `not_pre_touched` at matching sizes. |
| `virtual_array_bulk/` | `virtual_array/single_column/bulk/` times insertion into reserved storage. Preparation, size checking and destruction are excluded. |

Bulk `calculated`, `copy`, `range_copy` and `default` became `calculated_append`, `element_copy`, `span_copy` and `default_initialise`. The same renames apply to the `unchecked_` variants. **Start a new baseline for `default_assign`** because the compiler can now remove redundant initialisation before assignment. The old benchmark forced both writes.

The old `resident` label is now `pre_touched`. Writing the destination before timing cannot guarantee continued residency. The old `first_touch` label is now `not_pre_touched` because allocators may reuse pages.

## Compare revisions

From the candidate checkout, compare local edits against `dev`:

```powershell
./out/build/ioj/rust-tools/release/benchmark-tools compare --baseline dev --prepare-only
./out/build/ioj/rust-tools/release/benchmark-tools compare --baseline dev --skip-build --baseline-worktree <printed-baseline>
```

Replace the placeholder with the path printed by preparation. For two commits, pass `--candidate <ref>` to both commands and `--candidate-worktree <printed-candidate>` to the second. Use identical workload options both times. Read `comparison.md` in the printed run directory. Lower tick time and higher throughput favor the candidate.

Fighter comparisons run the 2,000 and 4,000 fighter scripts by default. Both revisions must support `--fighter-stress` and contain identical selected scripts and `FighterSwarmBenchmark/swarm.scm`. Use a fresh baseline for the directly spawned swarms.

## Run one workload

| Measure | Command |
| --- | --- |
| Fighter tick time at 2,000 and 4,000 fighters | `./out/build/ioj/rust-tools/release/benchmark-tools fighter-simulation` |
| One scripted level | `./out/build/ioj/rust-tools/release/benchmark-tools ioj-simulation --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 20` |
| Frame memory | `./out/build/ioj/rust-tools/release/benchmark-tools frame-memory-level --seconds 20` |
| Unreal instances | `./out/build/ioj/rust-tools/release/benchmark-tools sandbox-ismc --instances 1000 --warmup-seconds 1 --seconds 2` |

To select fighter workloads, pass one `--level` per script to `fighter-simulation` or `compare` in the desired order. Paths are relative to the repository root. Each script runs in a fresh process.

```powershell
./out/build/ioj/rust-tools/release/benchmark-tools fighter-simulation --level LevelScripts/FighterSwarmBenchmark/fighters-4000.scm
```

To add a workload, copy `fighters-2000.scm` beside it and change the formation dimensions. Each of the two teams gets one grid, so `#(30 10 5)` produces 3,000 fighters. Choose distinct populations for one report. The native `--fighter-stress` flag checks that the authored population stays constant through warmup and measurement without replacements.

For Unreal instance runs, enable `SandboxISMCLab` in the [Unreal project](../unreal/Sandbox.uproject) and rebuild the editor in each revision. Use `sandbox-ismc-revision-ab` for comparisons. Inspect `metrics.csv`, `result.json`, and the Insights `capture.utrace` in the printed directory.

## Load 100,000 scripted fighters

Run the opt-in Release target from a prepared Windows checkout.

```powershell
cmake --preset ioj-benchmark
cmake --build out/build/ioj-benchmark --target benchmark-fighter-swarm-load
```

Both builders use the same wing layout. `grid` builds a list of positions and maps it to entities. `direct` constructs each entity during grid traversal. The runner warms up each builder, then alternates their order across five samples in fresh processes. It verifies all 100,000 decoded fighters and writes timings and peak working sets to `.local/benchmarks/fighter-swarm-load/comparison.csv`.

`formation_ms` covers Scheme entity creation and assembly. `level_ms` covers the final level constructor, including its copy of the supplied entity list. `total_ms` runs from interpreter setup through native validation. Each timed Scheme phase includes a small module call. The benchmark gives the final syntax tree a three-million-node allowance. The production loader allows one million nodes.

## Benchmark the game

Use `ioj.exe benchmark --level <path> --seconds <N>` in a staged game. Choose `--display-mode windowed` or `borderless` to measure the rendered battle. Choose `headless` to run the fixed-step simulation. Durations are simulated seconds, rounded up to whole ticks after warmup. Each measured run writes one JSON result to standard output.

With an existing Development cook, `cmake --workflow --preset unreal-shipping-benchmarking` stages an instrumented Shipping game under `Win64/ShippingBenchmarking/stage` in the game artifact directory. The preset enables Tracy, GPU profiling and game logging. Use the Development build for Unreal Insights startup captures (`--startup-trace <file.utrace>`). Build only the engine-free runner with `cmake --workflow --preset ioj-headless`.

## Capture a native Tracy trace

Open Tracy Profiler, then run from the repository root:

```powershell
cmake --preset ioj-benchmark
cmake --build --preset ioj-headless
.\out\build\ioj-benchmark\bin\ioj-headless.exe benchmark --level LevelScripts/FighterSwarmBenchmark/fighters-2000.scm --seconds 20 --fighter-stress --warmup-seconds 5 --saturation-timeout-seconds 60 --wait-for-profiler 60
```

Connect to the waiting local process. After it exits, save the capture from Tracy as `.local/benchmarks/run.tracy`. With a compatible `tracy-csvexport` on PATH, locate the steady-state interval:

```powershell
./out/build/ioj/rust-tools/release/benchmark-tools tracy-report --trace .local/benchmarks/run.tracy --filter "Benchmark measured ticks"
```

Run the report again with a subsystem `--filter` and the interval's `--from-seconds` and `--to-seconds`. Compare the same window and workload for subsystem probes and full ticks.
