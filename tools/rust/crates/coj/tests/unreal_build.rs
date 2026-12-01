mod support;
#[cfg(windows)]
use std::fs;
use support::coj;

#[test]
fn requires_all_arguments_and_existing_files() {
    let directory = ioj_test_support::temp_dir("coj unreal build ");
    let root = directory.path();
    let output = coj(root).arg("unreal-build").output().unwrap();
    assert_eq!(output.status.code(), Some(2));
    let output = coj(root)
        .args([
            "unreal-build",
            "--build-script",
            "missing.bat",
            "--target",
            "SandboxEditor",
            "--platform",
            "Win64",
            "--configuration",
            "DebugGame",
            "--project",
            "missing.uproject",
            "--native-toolchain",
            "native",
        ])
        .output()
        .unwrap();
    assert!(!output.status.success());
    assert!(String::from_utf8_lossy(&output.stderr).contains("build script file is missing"));
}

#[cfg(windows)]
#[test]
fn batch_launch_preserves_arguments_environment_and_full_exit_code() {
    for extension in ["bat", "cmd"] {
        let directory = ioj_test_support::temp_dir("coj unreal build ");
        let root = directory.path();
        let script = root.join(format!("build & script.{extension}"));
        let project = root.join("game & project.uproject");
        fs::write(&project, "{}").unwrap();
        fs::write(&script, "@echo off\r\n>arguments.txt echo %1\r\n>>arguments.txt echo %2\r\n>>arguments.txt echo %3\r\n>>arguments.txt echo %4\r\n>>arguments.txt echo %5\r\n>>arguments.txt echo %IOJ_NATIVE_TOOLCHAIN%\r\n>>arguments.txt echo %MSBUILDDISABLENODEREUSE%\r\nexit /b 259\r\n").unwrap();
        let mut command = coj(root);
        command
            .args(["unreal-build", "--build-script"])
            .arg(&script)
            .args([
                "--target",
                "SandboxEditor",
                "--platform",
                "Win64",
                "--configuration",
                "DebugGame",
                "--project",
            ])
            .arg(&project)
            .args(["--native-toolchain", "test-native"]);
        let output = command.output().unwrap();
        assert_eq!(output.status.code(), Some(259), "{output:?}");
        let text = fs::read_to_string(root.join("arguments.txt")).unwrap();
        let values = text
            .lines()
            .map(|s| s.trim_matches('"'))
            .collect::<Vec<_>>();
        assert_eq!(
            values,
            [
                "SandboxEditor",
                "Win64",
                "DebugGame",
                &format!("-Project={}", project.display()),
                "-WaitMutex",
                "test-native",
                "1"
            ]
        );
        fs::remove_file(&project).unwrap();
        let output = command.output().unwrap();
        assert!(!output.status.success());
        assert!(String::from_utf8_lossy(&output.stderr).contains("project file is missing"));
    }
}

#[test]
#[cfg(windows)]
fn launch_failure_is_diagnostic() {
    let directory = ioj_test_support::temp_dir("coj unreal build ");
    let root = directory.path();
    fs::write(root.join("game.uproject"), "{}").unwrap();
    fs::write(root.join("build.cmd"), "@exit /b 0\r\n").unwrap();
    let output = coj(root)
        .args([
            "unreal-build",
            "--build-script",
            "build.cmd",
            "--target",
            "Sandbox\nEditor",
            "--platform",
            "Win64",
            "--configuration",
            "Development",
            "--project",
            "game.uproject",
            "--native-toolchain",
            "native",
        ])
        .output()
        .unwrap();
    assert!(!output.status.success());
    assert!(
        String::from_utf8_lossy(&output.stderr).contains("Unable to start Unreal build script")
    );
}
