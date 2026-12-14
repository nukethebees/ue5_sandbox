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
    ImportGameAudio,
    GenerateScriptedLevelAssets,
    GenerateSlateDslSmokeAsset,
    GenerateWorldSoftTargetAssets,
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

fn build_targets(root: &Path, build: &Path, targets: &[&str]) -> Result<i32, String> {
    status(
        Command::new("cmake")
            .arg("--build")
            .arg(build)
            .arg("--target")
            .args(targets)
            .current_dir(root),
    )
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
    let commandlet = match args.operation {
        Operation::ResaveAssets => "ResavePackages",
        Operation::ImportGameAudio => "ImportGameAudio",
        Operation::GenerateScriptedLevelAssets => "GenerateScriptedLevelAssets",
        Operation::GenerateSlateDslSmokeAsset => "GenerateSlateDslSmokeAsset",
        Operation::GenerateWorldSoftTargetAssets => "GenerateWorldSoftTargetAssets",
    };
    let build = args
        .build_dir
        .unwrap_or_else(|| root.join("out/build/debug-game-editor"));
    let build = std::path::absolute(build).map_err(|e| e.to_string())?;
    let code = build_targets(&root, &build, &["editor"])?;
    if code != 0 {
        return Ok(code);
    }
    let settings = settings(&build)?;
    let project = &settings.project;
    let editor = &settings.editor_cmd;
    let mut command = Command::new(editor);
    command.arg(project).current_dir(&root);
    command.arg(format!("-run={commandlet}"));
    if commandlet == "ResavePackages" {
        command.args(["-projectonly", "-fixupredirects", "-unattended"]);
    } else {
        command.args(["-unattended", "-nop4", "-nosplash", "-nosound", "-stdout"]);
        if commandlet == "GenerateWorldSoftTargetAssets" {
            command.args(["-RenderOffscreen", "-AllowCommandletRendering"]);
        } else {
            command.arg("-nullrhi");
        }
    }
    status(&mut command)
}
