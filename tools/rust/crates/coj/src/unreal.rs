use clap::ValueEnum;
use serde::Deserialize;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

#[derive(clap::Args)]
pub(super) struct Arguments {
    #[arg(value_enum)]
    operation: Operation,
    #[arg(long)]
    build_dir: Option<PathBuf>,
}

#[derive(Clone, ValueEnum)]
enum Operation {
    ResaveAssets,
}

#[derive(Deserialize)]
struct Paths {
    project: PathBuf,
    editor_cmd: PathBuf,
}

fn settings(build: &Path) -> Result<Paths, String> {
    let path = build.join("unreal-paths.json");
    serde_json::from_slice(&fs::read(&path).map_err(|error| {
        format!(
            "Cannot read {}: {error}. Configure the Unreal build first.",
            path.display()
        )
    })?)
    .map_err(|error| format!("Invalid Unreal build paths: {error}"))
}

fn status(command: &mut Command) -> Result<i32, String> {
    command
        .status()
        .map(|status| status.code().unwrap_or(1))
        .map_err(|error| {
            format!(
                "Cannot launch {}: {error}",
                command.get_program().to_string_lossy()
            )
        })
}

pub fn run(args: Arguments) -> Result<i32, String> {
    let root = crate::worktree_root()?;
    let build = args
        .build_dir
        .unwrap_or_else(|| root.join("out/build/unreal-debug-game-editor"));
    let build = std::path::absolute(build).map_err(|e| e.to_string())?;

    let code = status(
        Command::new("cmake")
            .arg("--build")
            .arg(&build)
            .args(["--target", "editor"])
            .current_dir(&root),
    )?;
    if code != 0 {
        return Ok(code);
    }

    let settings = settings(&build)?;
    match args.operation {
        Operation::ResaveAssets => status(
            Command::new(settings.editor_cmd)
                .arg(settings.project)
                .args([
                    "-run=ResavePackages",
                    "-projectonly",
                    "-fixupredirects",
                    "-unattended",
                ])
                .current_dir(root),
        ),
    }
}
