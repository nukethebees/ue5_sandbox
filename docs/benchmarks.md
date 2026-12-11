# Benchmarks

Build the revision-local driver with `cmake --build --preset native --target benchmark-tools-host`.

Build first. Keep all measurement runs within three minutes and avoid competing workloads. Warm up before sampling. Results go under `.local/benchmarks/`.

## Compare revisions

From the candidate checkout, compare local edits against `dev`:

```powershell
./out/build/native/rust-tools/release/benchmark-tools compare --baseline dev --prepare-only
./out/build/native/rust-tools/release/benchmark-tools compare --baseline dev --skip-build --baseline-worktree <printed-baseline>
```

Replace the placeholder with the path printed by preparation. For two commits, pass `--candidate <ref>` to both commands and `--candidate-worktree <printed-candidate>` to the second. Use identical workload options both times. Read `comparison.md` in the printed run directory. Lower tick time and higher throughput favor the candidate.

## Run one workload

| Measure | Command |
| --- | --- |
| Fighter tick time at 2,000 and 4,000 fighters | `./out/build/native/rust-tools/release/benchmark-tools fighter-simulation` |
| One scripted level | `./out/build/native/rust-tools/release/benchmark-tools native-simulation --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 20` |
| Frame memory | `./out/build/native/rust-tools/release/benchmark-tools frame-memory-level --seconds 20` |
| Unreal instances | `./out/build/native/rust-tools/release/benchmark-tools sandbox-ismc --instances 1000 --warmup-seconds 1 --seconds 2` |

For Unreal instance runs, enable `SandboxISMCLab` in the [Unreal project](../unreal/Sandbox.uproject) and rebuild the editor in each revision. Use `sandbox-ismc-revision-ab` for comparisons. Inspect `metrics.csv`, `result.json`, and the Insights `capture.utrace` in the printed directory.

## Load 100,000 scripted fighters

Run the opt-in Release target from a prepared Windows checkout.

```powershell
cmake --preset native-benchmark
cmake --build out/build/native-benchmark --target benchmark-fighter-swarm-load
```

Both builders use the same wing layout. `grid` builds a list of positions and maps it to entities. `direct` constructs each entity during grid traversal. The runner warms up each builder, then alternates their order across five samples in fresh processes. It verifies all 100,000 decoded fighters and writes timings and peak working sets to `.local/benchmarks/fighter-swarm-load/comparison.csv`.

`formation_ms` covers Scheme entity creation and assembly. `level_ms` covers the final level constructor, including its copy of the supplied entity list. `total_ms` runs from interpreter setup through native validation. Each timed Scheme phase includes a small module call. The benchmark gives the final syntax tree a three-million-node allowance. The production loader allows one million nodes.

## Benchmark the game

Use `ioj.exe benchmark --level <path> --seconds <N>` in a staged game. Choose `--display-mode windowed` or `borderless` to measure the rendered battle. Choose `headless` to run the fixed-step simulation. Durations are simulated seconds, rounded up to whole ticks after warmup. Each measured run writes one JSON result to standard output.

With an existing Development cook, `cmake --workflow --preset shipping-benchmarking` stages an instrumented Shipping game under `Win64/ShippingBenchmarking/stage` in the game artifact directory. The preset enables Tracy, GPU profiling and game logging. Use the Development build for Unreal Insights startup captures (`--startup-trace <file.utrace>`). Build only the engine-free runner with `cmake --workflow --preset ioj-headless`.

## Benchmark the rendered observer

From the worktree root, run `tracy-profiler .local/benchmarks/latest.tracy` to open the last completed guarded capture. For a particular workload, open its link under `.local/benchmarks/latest/`, such as `SixFactionStress-windowed-ShippingBenchmarking.tracy` or `SixFactionStress-headless.tracy`. Reopen the same path after each run. These are hard links to the original capture, so the capture output and worktree must be on the same volume.

The Shipping benchmark uses the Shipping engine, the existing Win64 cook, and a native player with Tracy enabled. Build its stage, then capture gameplay into a fresh output directory.

```powershell
cmake --workflow --preset shipping-benchmarking
python tools/benchmarks/guarded_tracy.py --level LevelScripts/SixFactionStress/SixFactionStress.scm --seconds 4 --display-mode windowed --configuration ShippingBenchmarking --output .local/benchmarks/shipping-observer
```

`windowed` uses 1920×1080 and a fixed observer viewpoint chosen for SixFactionStress. Recording starts before the first simulation tick. Open `battle.tracy` in Tracy Profiler to inspect the native simulation. Read `player.log` for frame intervals, simulation time and CPU time inside Unreal’s tick, and `guard.json` for the exit status and peak job commit.

For a matched Development capture, build `cmake --build out/build/development --target stage`, use `--configuration Development`, and choose another output directory. Development also accepts `--insights` to record `battle.utrace`. The default `headless` mode uses the native fixed-step runner.

In a guarded Tracy capture, expand **Thinking** to see TaskManager allocation on its scheduled ticks and each entity type’s thinking and firing passes. Expand **fighters::Sim::think** for instructions, target updates, attack positioning and navigation. These zones time whole batches. Individual spatial queries and allocation events are recorded alongside these batches.

## Capture a native Tracy trace

For a guarded Windows run, build `ioj-headless`, then use a new output directory:

```powershell
python tools/benchmarks/guarded_tracy.py --level LevelScripts/SixFactionStress/SixFactionStress.scm --seconds 1.01 --output .local/benchmarks/six-faction-allocation
```

At 60 Hz the benchmark rounds 1.01 seconds up to 61 ticks, including the first TaskManager allocation on tick 1 and the next on tick 61. Expand `TaskManager::allocate` in Tracy to compare the stages of each call. Set `--seconds 60` for the longer battle.

The supervisor caps combined commit for the simulation and recorder at 48 GiB, keeps 16 GiB of host physical and commit headroom, and stops within three minutes of launch. The native capture starts before level loading and samples process RAM independently of simulation ticks. Read `guard.json` for the stop reason, `result.json` for completed work, and `battle.tracy` for the timeline. A forced stop can leave only the guard report and progress log.

Open Tracy Profiler, then run from the repository root:

```powershell
cmake --preset native-benchmark
cmake --build --preset ioj-headless
.\out\build\native-benchmark\bin\ioj-headless.exe benchmark --level LevelScripts/FighterSchedulingBenchmark/FighterSchedulingBenchmark.scm --seconds 20 --fighter-stress-cap 2000 --warmup-seconds 5 --saturation-timeout-seconds 60 --wait-for-profiler 60
```

Connect to the waiting local process. After it exits, save the capture from Tracy as `.local/benchmarks/run.tracy`. With a compatible `tracy-csvexport` on PATH, locate the steady-state interval:

```powershell
./out/build/native/rust-tools/release/benchmark-tools tracy-report --trace .local/benchmarks/run.tracy --filter "Benchmark measured ticks"
```

Run the report again with a subsystem `--filter` and the interval's `--from-seconds` and `--to-seconds`. Compare the same window and workload for subsystem probes and full ticks.

In Tracy's **Plots**, `Process/Working set` shows RAM resident for the whole Windows process. `Process/Private commit` shows privately committed bytes, including pages that Windows may have paged out. Both include memory outside the game allocators. They overlap, so read them separately. Guarded runs sample every 250 ms and at teardown. The simulation also samples at tick boundaries up to four times a second. The two `Process/Peak` plots include earlier process-lifetime spikes.

`Simulation/Game memory live` and `Simulation/Game memory peak` cover the simulation root allocator, including its arena backing. `Simulation/Scratch requested per tick` adds up scratch requests during each tick, even when the same memory was reused. `Simulation/Scratch block growths total` counts additional backing blocks acquired by the tick and phase pools since level creation. Capacity includes all retained blocks. Claimed bytes include allocation and alignment padding across those blocks.
