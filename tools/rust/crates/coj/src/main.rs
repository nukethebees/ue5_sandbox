use clap::Parser;
use std::path::PathBuf;
use std::process::{Command, ExitCode};

mod format;
mod tidy;
mod unreal;
mod unreal_build;

#[derive(clap::Parser)]
#[command(name = "coj", version)]
enum Cli {
    /// Format project sources (default: all).
    Format(format::Arguments),
    #[command(hide = true)]
    FormatFiles {
        lispb: PathBuf,
        #[command(flatten)]
        options: format::Arguments,
    },
    #[command(flatten)]
    Audit(tidy::Audit),
    /// Run project asset commandlets.
    Unreal(unreal::Arguments),
    /// Invoke Unreal's build script.
    UnrealBuild(unreal_build::Arguments),
}

fn worktree_root() -> Result<PathBuf, String> {
    let output = Command::new("git")
        .args(["rev-parse", "--show-toplevel"])
        .output()
        .map_err(|error| format!("Could not determine the Git worktree root: {error}"))?;

    if !output.status.success() {
        return Err(format!(
            "Could not determine the Git worktree root; run inside a Git worktree.\n{}",
            String::from_utf8_lossy(&output.stderr).trim_end()
        ));
    }

    let root = String::from_utf8(output.stdout)
        .map_err(|error| format!("Invalid Git worktree path: {error}"))?;
    Ok(PathBuf::from(root.trim_end_matches(['\r', '\n'])))
}

fn main() -> ExitCode {
    let result = match Cli::parse() {
        Cli::Format(args) => format::run(args),
        Cli::FormatFiles { lispb, options } => format::files(options, &lispb),
        Cli::Audit(args) => tidy::run(args),
        Cli::Unreal(args) => unreal::run(args),
        Cli::UnrealBuild(args) => unreal_build::run(args),
    };
    match result {
        Ok(code) => std::process::exit(code),
        Err(error) => {
            eprintln!("coj: {error}");
            ExitCode::FAILURE
        }
    }
}
