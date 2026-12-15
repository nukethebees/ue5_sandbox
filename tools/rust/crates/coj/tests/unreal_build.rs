#![cfg(windows)]

mod support;
use std::fs;
use support::coj;

#[test]
fn batch_launch_preserves_arguments_environment_and_full_exit_code() {
    for extension in ["bat", "cmd"] {
        let directory = ioj_test_support::temp_dir("coj unreal build ");
        let root = directory.path();
        let script = root.join(format!("build & script.{extension}"));
        let project = root.join("game & project.uproject");
        fs::write(&project, "{}").unwrap();
        fs::write(&script, "@echo off\r\n>arguments.txt echo %1\r\n>>arguments.txt echo %2\r\n>>arguments.txt echo %3\r\n>>arguments.txt echo %4\r\n>>arguments.txt echo %5\r\n>>arguments.txt echo %MSBUILDDISABLENODEREUSE%\r\nexit /b 259\r\n").unwrap();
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
            .arg(&project);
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
                "1"
            ]
        );
        fs::remove_file(&project).unwrap();
        let output = command.output().unwrap();
        assert!(!output.status.success());
        assert!(String::from_utf8_lossy(&output.stderr).contains("project file is missing"));
    }
}
