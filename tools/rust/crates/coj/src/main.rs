use std::path::{Path, PathBuf};
use std::process::{Command, ExitCode};

mod format;

mod benchmark;

mod profile_build;

mod unreal;

mod git;

mod git_cli;

mod integrate;

mod live_coding;

mod presets;

mod tidy;

mod unreal_build;

mod workspace;

const USAGE: &str = "Usage: coj <command>\n\nCommands:\n  presets [--check]      Generate/check CMake presets\n  policy [options]      Audit native C++ policy using syntax-only compilation\n  tidy [options]        Run LLVM analysis\n  unreal <operation>    Generate project files or authored assets\n  editor [options]      Build and launch the editor\n  run-staged [options]  Launch an existing staged game\n  benchmark <operation> Delegate to revision-local benchmark-tools\n  profile-build <profile> Time builds and analyze Clang traces\n  format [options]      Format sources using revision-local policy\n  unreal-build [options] Invoke the Unreal build script\n  prepare-worktree       Initialize the current worktree, retaining builds\n  git <command>          Run supported feature Git operations (coj git --help)\n  integrate [--keep-branch]  Privileged dev transaction; explicit user authorization required";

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

fn run(root: &Path, program: &str, arguments: &[&str]) -> Result<(), String> {
    let status = Command::new(program)
        .args(arguments)
        .current_dir(root)
        .status()
        .map_err(|error| format!("Could not run {program}: {error}"))?;

    if !status.success() {
        return Err(format!("{program} failed with {status}"));
    }

    Ok(())
}

fn update_submodules(root: &Path) -> Result<(), String> {
    println!("Synchronizing submodules");
    run(root, "git", &["submodule", "sync", "--recursive"])?;

    println!("Updating submodules");
    run(
        root,
        "git",
        &["submodule", "update", "--init", "--recursive"],
    )
}

fn prepare_worktree() -> Result<(), String> {
    let root = worktree_root()?;

    println!("[1/4] Preparing submodules");
    update_submodules(&root)?;

    println!("[2/4] Generating CMake presets");
    presets::generate(&root, false)?;

    println!("[3/4] Disabling Live Coding if saved settings exist");
    if let Err(error) = live_coding::disable(
        &unreal::project_directory(&root).join("Saved/Config/WindowsEditor/EditorPerProjectUserSettings.ini"),
    ) {
        eprintln!("coj: warning: Could not disable Live Coding in saved settings: {error}");
    }

    println!("[4/4] Generating code");
    run(&root, "cmake", &["--workflow", "--preset", "generate-code"])
}

fn main() -> ExitCode {
    let arguments = std::env::args_os().skip(1).collect::<Vec<_>>();

    let Some((command, args)) = arguments.split_first() else {
        eprintln!("{USAGE}");
        return ExitCode::from(2);
    };
    let result = match command.to_str() {
        Some("format") => format::run(args),
        Some("presets") => presets::run(args),
        Some("tidy" | "policy") => tidy::run(&arguments),
        Some("unreal") => unreal::run(args),
        Some("editor") => unreal::editor(args),
        Some("run-staged") => unreal::run_staged(args),
        Some("benchmark") => benchmark::run(args),
        Some("profile-build") => profile_build::run(args),
        Some("unreal-build") => unreal_build::run(args),
        Some("git") => git::run(args),
        Some("integrate") => integrate::run(args).map(|()| 0),
        Some("prepare-worktree") if args.is_empty() => prepare_worktree().map(|()| 0),
        Some("--version") if args.is_empty() => {
            println!("coj {}", env!("CARGO_PKG_VERSION"));
            return ExitCode::SUCCESS;
        }
        Some("--help" | "-h") if args.is_empty() => {
            println!("{USAGE}");
            return ExitCode::SUCCESS;
        }
        _ => {
            eprintln!("{USAGE}");
            return ExitCode::from(2);
        }
    };
    match result {
        Ok(code) => std::process::exit(code),
        Err(error) => {
            eprintln!("coj: {error}");
            ExitCode::FAILURE
        }
    }
}
