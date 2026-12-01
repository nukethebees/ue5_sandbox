use std::fs;
use std::path::Path;
use std::process::{Command, Output};

fn git(root: &Path, arguments: &[&str]) {
    let output = Command::new("git")
        .args(arguments)
        .current_dir(root)
        .output()
        .unwrap();
    assert!(output.status.success(), "{output:?}");
}

fn fixture() -> ioj_test_support::TempDir {
    let directory = ioj_test_support::temp_dir("coj test ");
    git(directory.path(), &["init", "--quiet"]);
    fs::create_dir_all(directory.path().join("cmake/presets")).unwrap();
    fs::write(
        directory.path().join("cmake/presets/generate.py"),
        include_str!("fixtures/generate.py"),
    )
    .unwrap();
    fs::write(
        directory.path().join("CMakeLists.txt"),
        include_str!("fixtures/CMakeLists.txt"),
    )
    .unwrap();
    directory
}

fn tool(root: &Path, arguments: &[&str]) -> Command {
    let mut command = Command::new(env!("CARGO_BIN_EXE_coj"));
    command.args(arguments).current_dir(root);
    command
}

fn invoke(root: &Path, arguments: &[&str]) -> Output {
    tool(root, arguments).output().unwrap()
}

#[test]
fn help_and_invalid_arguments_do_not_start_initialization() {
    let directory = ioj_test_support::temp_dir("coj test ");
    let version = invoke(directory.path(), &["--version"]);
    assert!(version.status.success());
    assert_eq!(
        String::from_utf8_lossy(&version.stdout).trim(),
        concat!("coj ", env!("CARGO_PKG_VERSION"))
    );
    let help = invoke(directory.path(), &["--help"]);
    assert!(help.status.success());
    let help = String::from_utf8_lossy(&help.stdout);
    assert!(help.contains("prepare-worktree"));
    for arguments in [
        vec![],
        vec!["unknown"],
        vec!["start"],
        vec!["prepare-worktree", "--skip-build"],
    ] {
        let output = invoke(directory.path(), &arguments);
        assert_eq!(output.status.code(), Some(2));
        assert!(output.stdout.is_empty());
    }
}

#[test]
fn outside_worktree_fails_without_removing_out() {
    let directory = ioj_test_support::temp_dir("coj test ");
    fs::create_dir(directory.path().join("out")).unwrap();
    let output = invoke(directory.path(), &["prepare-worktree"]);
    assert!(!output.status.success());
    assert!(String::from_utf8_lossy(&output.stderr).contains("run inside a Git worktree"));
    assert!(directory.path().join("out").is_dir());
}

#[test]
fn nested_linked_worktree_preserves_build_output_and_runs_preparation() {
    let directory = fixture();
    git(directory.path(), &["add", "."]);
    git(
        directory.path(),
        &[
            "-c",
            "user.name=Test",
            "-c",
            "user.email=test@example.invalid",
            "-c",
            "commit.gpgsign=false",
            "commit",
            "--quiet",
            "-m",
            "fixture",
        ],
    );
    git(
        directory.path(),
        &["worktree", "add", "--detach", "linked worktree"],
    );
    let root = directory.path().join("linked worktree");
    for path in [
        directory.path().join("out"),
        root.join("out"),
        root.join("nested/out"),
    ] {
        fs::create_dir_all(&path).unwrap();
        fs::write(path.join("keep.txt"), "original").unwrap();
    }
    fs::write(root.join("untracked.txt"), "source").unwrap();
    let settings = root.join("Saved/Config/WindowsEditor/EditorPerProjectUserSettings.ini");
    fs::create_dir_all(settings.parent().unwrap()).unwrap();
    fs::write(
        &settings,
        "[/Script/LiveCoding.LiveCodingSettings]\r\nbEnabled=True ; keep\r\n",
    )
    .unwrap();

    let output = tool(&root.join("nested"), &["prepare-worktree"])
        .output()
        .unwrap();
    assert!(output.status.success(), "{output:?}");
    assert_eq!(
        fs::read_to_string(root.join("out/keep.txt")).unwrap(),
        "original"
    );
    assert_eq!(
        fs::read_to_string(settings).unwrap(),
        "[/Script/LiveCoding.LiveCodingSettings]\r\nbEnabled=False ; keep\r\n"
    );
    assert!(directory.path().join("out/keep.txt").is_file());
    assert!(root.join("nested/out/keep.txt").is_file());
    assert_eq!(
        fs::read_to_string(root.join("untracked.txt")).unwrap(),
        "source"
    );
    assert_eq!(
        fs::read_to_string(root.join("phases.txt"))
            .unwrap()
            .lines()
            .collect::<Vec<_>>(),
        ["presets", "generate-code"]
    );
    let stdout = String::from_utf8_lossy(&output.stdout);
    for phase in 1..=4 {
        assert!(stdout.contains(&format!("[{phase}/4]")), "{stdout}");
    }
}

#[test]
fn missing_out_and_saved_settings_are_allowed() {
    let directory = fixture();
    let output = invoke(directory.path(), &["prepare-worktree"]);
    assert!(output.status.success(), "{output:?}");
    assert!(!directory.path().join("Saved").exists());
}

#[test]
fn invalid_saved_settings_warn_and_allow_code_generation() {
    let directory = fixture();
    let settings = directory
        .path()
        .join("Saved/Config/WindowsEditor/EditorPerProjectUserSettings.ini");
    fs::create_dir_all(settings.parent().unwrap()).unwrap();
    fs::write(&settings, [0xff]).unwrap();

    let output = invoke(directory.path(), &["prepare-worktree"]);
    assert!(output.status.success(), "{output:?}");
    assert!(
        String::from_utf8_lossy(&output.stderr).contains("warning: Could not disable Live Coding")
    );
    assert_eq!(
        fs::read_to_string(directory.path().join("phases.txt"))
            .unwrap()
            .lines()
            .collect::<Vec<_>>(),
        ["presets", "generate-code"]
    );
    assert_eq!(fs::read(settings).unwrap(), [0xff]);
}

#[test]
fn failed_preset_generation_stops_before_cmake() {
    let directory = fixture();
    fs::write(
        directory.path().join("cmake/presets/generate.py"),
        "raise SystemExit(23)\n",
    )
    .unwrap();
    let output = invoke(directory.path(), &["prepare-worktree"]);
    assert!(!output.status.success());
    assert!(String::from_utf8_lossy(&output.stderr).contains("python failed"));
    assert!(!String::from_utf8_lossy(&output.stdout).contains("Generating code"));
    assert!(!directory.path().join("phases.txt").exists());
}

#[test]
fn failed_code_generation_returns_failure() {
    let directory = fixture();
    fs::write(
        directory.path().join("CMakeLists.txt"),
        "message(FATAL_ERROR \"fixture failure\")\n",
    )
    .unwrap();
    let output = invoke(directory.path(), &["prepare-worktree"]);
    assert!(!output.status.success());
    assert!(String::from_utf8_lossy(&output.stderr).contains("cmake failed"));
    assert!(String::from_utf8_lossy(&output.stdout).contains("Generating code"));
    assert_eq!(
        fs::read_to_string(directory.path().join("phases.txt")).unwrap(),
        "presets\n"
    );
}
