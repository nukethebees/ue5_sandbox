use crate::{
    cli::{CompareOptions, SimulationOptions},
    ioj,
    revision::{self, Revisions, Run, Source},
    support::*,
};
use serde_json::json;
use std::{
    fs,
    path::{Component, Path},
};

fn parse_measurement_sequence(args: &CompareOptions) -> Result<Vec<revision::Repetition>> {
    let Some(order) = &args.order else {
        return Ok(revision::balanced_repetitions(
            args.repetitions.unwrap_or(2),
            0,
        ));
    };
    let order = order.to_ascii_uppercase();
    let count_a = order.bytes().filter(|&side| side == b'A').count();
    let count_b = order.bytes().filter(|&side| side == b'B').count();
    if count_a == 0 || count_a != count_b || count_a > 100 || count_a + count_b != order.len() {
        return Err(
            "--order must contain only A and B, with equal counts of 1 to 100 per side.".into(),
        );
    }
    let mut repetitions = [0, 0];
    Ok(order
        .bytes()
        .enumerate()
        .map(|(index, side)| {
            let side_index = usize::from(side == b'B');
            repetitions[side_index] += 1;
            revision::Repetition {
                sequence: index as u32 + 1,
                repetition: repetitions[side_index],
                side: if side == b'A' {
                    "baseline"
                } else {
                    "candidate"
                }
                .into(),
                warmup: false,
            }
        })
        .collect())
}

pub fn run_ioj_comparison(args: &CompareOptions, arguments: &[String]) -> Result<()> {
    let baseline = &args.baseline;
    if args.level.is_empty()
        || Path::new(&args.level)
            .components()
            .any(|component| !matches!(component, Component::Normal(_) | Component::CurDir))
    {
        return Err("--level must be a path within each revision, relative to its root.".into());
    }
    let sequence = parse_measurement_sequence(args)?;
    if args.skip_build
        && (args.baseline_worktree.is_none()
            || (args.candidate.is_some() && args.candidate_worktree.is_none()))
    {
        return Err("--skip-build requires a supplied worktree for each explicit commit.".into());
    }
    let root = find_repository_root(&std::env::current_dir()?)?;
    for path in [
        args.baseline_worktree.as_deref(),
        args.candidate_worktree.as_deref(),
    ]
    .into_iter()
    .flatten()
    {
        let path = resolve_absolute_path(&root, path)?;
        if !revision::paths_equal(&path, &root) {
            revision::validate_owned_path(&path, &root)?;
        }
    }
    let mut run = Run::new(
        &root,
        "compare",
        &args.output_dir,
        json!({"arguments":arguments,"sequence":sequence}),
        "",
        true,
    )?;
    println!("Artifacts: {}", run.directory.display());
    if args.prepare_only {
        run.manifest["purpose"] = json!("preparation");
        run.write_manifest()?;
    }

    // Capture failures at each ownership boundary so every acquired worktree is finalized.
    let result = (|| {
        let mut baseline_input = Revisions::new(
            &root,
            baseline,
            args.baseline_worktree.as_deref(),
            args.keep_worktrees,
            &run.directory,
        )?;
        let result = (|| {
            let mut candidate_input = if let Some(candidate) = &args.candidate {
                Some(Revisions::new(
                    &root,
                    candidate,
                    args.candidate_worktree.as_deref(),
                    args.keep_worktrees,
                    &run.directory,
                )?)
            } else {
                None
            };
            let candidate = candidate_input
                .as_ref()
                .map_or(&baseline_input.candidate, |input| &input.baseline);
            let baseline = &baseline_input.baseline;
            let operation = (|| {
                record_comparison_inputs(&mut run, &args.level, baseline, candidate)?;

                if !args.skip_build {
                    ioj::prepare_comparison(&baseline_input, candidate_input.as_ref())?;
                }
                revision::verify_source_unchanged(baseline)?;
                revision::verify_source_unchanged(candidate)?;

                write_source_diffs(&run, baseline, candidate)?;

                if args.prepare_only {
                    return write_preparation_result(
                        &mut run,
                        baseline,
                        candidate,
                        arguments,
                        args.candidate.is_some(),
                    );
                }

                run_sequence(&mut run, args, &sequence, baseline, candidate)
            })();

            if operation.is_ok() && args.prepare_only {
                baseline_input.keep = true;
                if let Some(input) = &mut candidate_input {
                    input.keep = true;
                }
            }

            match candidate_input {
                Some(input) => input.cleanup_worktrees(operation),
                None => operation,
            }
        })();
        baseline_input.cleanup_worktrees(result)
    })();
    run.finish_run(result)
}

fn record_comparison_inputs(
    run: &mut Run,
    level: &str,
    baseline: &Source,
    candidate: &Source,
) -> Result<()> {
    run.manifest["provenance"] =
        json!({"baseline":baseline,"candidate":candidate,"orchestrator":std::env::current_exe()?});
    run.write_manifest()?;

    run.manifest["configuration"]["levelSha256"] = json!(matching_script_hash(
        &baseline.root,
        &candidate.root,
        level
    )?);
    run.write_manifest()
}

fn matching_script_hash(baseline: &Path, candidate: &Path, script: &str) -> Result<String> {
    let read = |root: &Path| -> Result<Vec<u8>> {
        let path = root.join(script);
        revision::validate_owned_path(&path, root)?;
        Ok(fs::read(&path).map_err(|e| format!("{}: {e}", path.display()))?)
    };
    let bytes = read(baseline)?;
    if bytes != read(candidate)? {
        return Err(format!("Level script differs between revisions: {script}").into());
    }
    Ok(revision::sha256_hex(&bytes))
}

fn write_source_diffs(run: &Run, baseline: &Source, candidate: &Source) -> Result<()> {
    let diff = revision::run_git_capture_bytes(
        &candidate.root,
        &[
            "diff",
            "--no-ext-diff",
            "--no-textconv",
            "--binary",
            &baseline.commit,
            &candidate.commit,
            "--",
        ],
    )?;
    fs::write(run.path("source.diff"), diff)?;

    if candidate.dirty {
        fs::write(
            run.path("candidate-working-tree.diff"),
            revision::run_git_capture_bytes(
                &candidate.root,
                &[
                    "diff",
                    "HEAD",
                    "--binary",
                    "--no-ext-diff",
                    "--no-textconv",
                    "--",
                ],
            )?,
        )?;
    }

    Ok(())
}

fn write_preparation_result(
    run: &mut Run,
    baseline: &Source,
    candidate: &Source,
    arguments: &[String],
    explicit_candidate: bool,
) -> Result<()> {
    write_json(
        &run.path("preparation.json"),
        &json!({"baseline":baseline,"candidate":candidate,"arguments":arguments}),
    )?;
    run.expect_artifact("preparation.json")?;
    run.validate_artifacts()?;
    println!(
        "Prepared baseline: {}\nPrepared candidate: {}",
        baseline.root.display(),
        candidate.root.display()
    );
    println!(
        "Repeat the same command with --skip-build --baseline-worktree \"{}\"{} (omit --prepare-only).",
        baseline.root.display(),
        if explicit_candidate {
            format!(" --candidate-worktree \"{}\"", candidate.root.display())
        } else {
            String::new()
        }
    );
    Ok(())
}

fn run_sequence(
    run: &mut Run,
    args: &CompareOptions,
    sequence: &[revision::Repetition],
    baseline: &Source,
    candidate: &Source,
) -> Result<()> {
    revision::verify_source_unchanged(baseline)?;
    revision::verify_source_unchanged(candidate)?;

    write_json(&run.path("sequence.json"), &sequence)?;
    run.expect_artifact("sequence.json")?;
    run.set_status("running")?;

    for item in sequence {
        let source = if item.side == "baseline" {
            baseline
        } else {
            candidate
        };
        let directory = run.path(&format!("runs/{}-{}", item.sequence, item.side));
        let options = SimulationOptions {
            level: source.root.join(&args.level),
            seconds: args.seconds,
            game_speed: args.game_speed,
            profiling: args.profiling,
            build_preset: ioj::BENCHMARK_PRESET.into(),
            skip_build: true,
        };
        ioj::run_simulation_benchmark(&source.root, &options, Some(&directory))?;
    }

    revision::verify_source_unchanged(baseline)?;
    revision::verify_source_unchanged(candidate)?;

    // Either stream can be empty on a successful launch.
    for item in sequence {
        let directory = run.path(&format!("runs/{}-{}", item.sequence, item.side));
        for name in ["stdout.log", "stderr.log"] {
            let path = directory.join(name);
            if !path.is_file() {
                return Err(format!("Missing process log: {}", path.display()).into());
            }
        }
    }
    run.validate_artifacts()
}
