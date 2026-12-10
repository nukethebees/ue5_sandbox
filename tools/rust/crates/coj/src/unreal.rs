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
    GenerateUiGlowMaterial,
    GenerateWorldSoftTargetAssets,
    GenerateMigratedMaterials,
    GenerateCelestialAnalyticMaterial,
    GenerateSpaceDustMaterial,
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
    let (commandlet, artifact, prerequisite) = match args.operation {
        Operation::ResaveAssets => ("ResavePackages", None, None),
        Operation::ImportGameAudio => ("ImportGameAudio", None, None),
        Operation::GenerateScriptedLevelAssets => ("GenerateScriptedLevelAssets", None, None),
        Operation::GenerateSlateDslSmokeAsset => ("GenerateSlateDslSmokeAsset", None, None),
        Operation::GenerateUiGlowMaterial => ("MaterialSynth", Some("UiGlowComposite"), None),
        Operation::GenerateWorldSoftTargetAssets => (
            "GenerateWorldSoftTargetAssets",
            Some("SoftTargetWorld"),
            None,
        ),
        Operation::GenerateMigratedMaterials => (
            "MaterialSynth",
            Some("all"),
            Some("compile-migrated-materials"),
        ),
        Operation::GenerateCelestialAnalyticMaterial => {
            ("MaterialSynth", Some("CelestialAnalytic"), None)
        }
        Operation::GenerateSpaceDustMaterial => (
            "MaterialSynth",
            Some("SpaceDust"),
            Some("compile-space-dust-material"),
        ),
    };
    let build = args
        .build_dir
        .unwrap_or_else(|| root.join("out/build/debug-game-editor"));
    let build = std::path::absolute(build).map_err(|e| e.to_string())?;
    let mut targets = vec!["editor"];
    targets.extend(prerequisite);
    let code = build_targets(&root, &build, &targets)?;
    if code != 0 {
        return Ok(code);
    }
    let settings = settings(&build)?;
    let project = &settings.project;
    let editor = &settings.editor_cmd;
    let base = || {
        let mut command = Command::new(editor);
        command.arg(project).current_dir(&root);
        command
    };
    if let Some(artifact) = artifact {
        let artifacts = project.with_file_name("Intermediate").join("MaterialGen");
        let mut command = base();
        command.arg("-run=MaterialSynth");
        if artifact == "all" {
            command.arg(format!("-ArtifactDirectory={}", artifacts.display()))
                .arg("-ArtifactList=UiGlowComposite,RadarDisplay,EnergyShield,SpaceEnergyField,GlowingCross,VertexRipple,ConstructionSpawn,PlanetAtmosphere,PlanetSurface,TacticalScan,CelestialAnalytic")
                .arg("-GenerateAll");
        } else {
            command
                .arg(format!(
                    "-Artifact={}",
                    artifacts.join(format!("{artifact}.smat")).display()
                ))
                .arg("-Generate");
        }
        command.args([
            "-RenderOffscreen",
            "-AllowCommandletRendering",
            "-unattended",
            "-nop4",
            "-nosplash",
            "-nosound",
            "-stdout",
        ]);
        let code = status(&mut command)?;
        if code != 0 || commandlet != "GenerateWorldSoftTargetAssets" {
            return Ok(code);
        }
    }
    let mut command = base();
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
