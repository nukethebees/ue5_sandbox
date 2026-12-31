use crate::cli::SimulationOptions;
use crate::revision::{self, Revisions};
use crate::support::*;
use std::{fs, path::Path, process::Command};

pub const BENCHMARK_PRESET: &str = "win-x64-clangcl-release-unity";

fn build_game(root: &Path, preset: &str) -> Result<()> {
    run_process_inherited(root, "cmake", &["--preset", preset])?;
    run_process_inherited(
        root,
        "cmake",
        &["--build", "--preset", preset, "--target", "ioj-game"],
    )
}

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
    build_game(target, BENCHMARK_PRESET)
}

pub fn run_simulation_benchmark(
    root: &Path,
    args: &SimulationOptions,
    logs: Option<&Path>,
) -> Result<()> {
    if !args.skip_build {
        build_game(root, &args.build_preset)?;
    }
    let executable = root
        .join("out/build")
        .join(&args.build_preset)
        .join(if args.build_preset.contains("-asan") {
            "bin/ioj.exe"
        } else {
            "ioj/app/ioj.exe"
        });
    let level = resolve_absolute_path(&std::env::current_dir()?, &args.level)?;
    if !level.is_file() {
        return Err(format!("The level path does not exist: '{}'.", level.display()).into());
    }

    let mut command = Command::new(executable);
    command.current_dir(root);
    if args.profiling {
        command.arg("--profiling");
    }
    command
        .args(["--display-mode", "headless", "benchmark", "--level"])
        .arg(level)
        .arg("--seconds")
        .arg(args.seconds.to_string())
        .arg("--game-speed")
        .arg(args.game_speed.to_string());
    launch(&mut command, logs)
}

fn launch(command: &mut Command, logs: Option<&Path>) -> Result<()> {
    if let Some(directory) = logs {
        fs::create_dir_all(directory)?;
        command
            .stdout(fs::File::create(directory.join("stdout.log"))?)
            .stderr(fs::File::create(directory.join("stderr.log"))?);
    }

    let status = command.status().map_err(|error| {
        format!(
            "Unable to run {}: {error}",
            command.get_program().to_string_lossy()
        )
    })?;
    if !status.success() {
        return Err(Box::new(ProcessFailure(status.code().unwrap_or(1))));
    }
    Ok(())
}

#[cfg(test)]
#[path = "../tests/ioj/mod.rs"]
mod tests;
