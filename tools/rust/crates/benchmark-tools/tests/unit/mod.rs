use crate::{revision::*, support::*};
use std::fs;

fn repository_fixture() -> ioj_test_support::TempDir {
    let directory = ioj_test_support::temp_dir("benchmark source ");
    let root = directory.path();
    run_git_capture(root, &["init"]).unwrap();
    run_git_capture(root, &["config", "user.name", "Benchmark test"]).unwrap();
    run_git_capture(root, &["config", "user.email", "benchmark@example.invalid"]).unwrap();
    fs::write(root.join(".gitignore"), ".local/\nout/\n").unwrap();
    fs::write(root.join("CMakeLists.txt"), "# fixture\n").unwrap();
    fs::write(root.join("source.txt"), "original").unwrap();
    run_git_capture(root, &["add", "."]).unwrap();
    run_git_capture(root, &["commit", "-m", "fixture"]).unwrap();
    directory
}

#[test]
fn fingerprint_tracks_dirty_and_untracked_files_but_excludes_artifacts() {
    let directory = repository_fixture();
    let root = directory.path();
    let artifacts = root.join("results");
    fs::create_dir(&artifacts).unwrap();
    fs::write(artifacts.join("capture.json"), "one").unwrap();
    let clean = capture_source_identity(root, Some(&artifacts)).unwrap();
    assert!(!clean.dirty);
    fs::write(artifacts.join("capture.json"), "two").unwrap();
    verify_source_unchanged(&clean).unwrap();
    fs::write(root.join("source.txt"), "edited").unwrap();
    assert!(verify_source_unchanged(&clean).is_err());
    let dirty = capture_source_identity(root, Some(&artifacts)).unwrap();
    assert!(dirty.dirty);
    fs::write(root.join("untracked.txt"), "one").unwrap();
    let untracked = capture_source_identity(root, Some(&artifacts)).unwrap();
    assert_ne!(dirty.untracked_sha256, untracked.untracked_sha256);
    fs::write(root.join("untracked.txt"), "two").unwrap();
    assert!(verify_source_unchanged(&untracked).is_err());
}

#[test]
fn owned_baselines_are_detached_and_cleaned_and_supplied_ones_retained() {
    let directory = repository_fixture();
    let root = directory.path();
    for supplied in [None, Some(".")] {
        let revisions =
            Revisions::new(root, "HEAD", supplied, false, &root.join(".local/results")).unwrap();
        assert_eq!(revisions.baseline.root, root);
        assert!(!revisions.owned);
        revisions.cleanup_worktrees(Ok(())).unwrap();
        assert!(root.join(".git").exists());
    }
    fs::write(root.join("source.txt"), "working copy").unwrap();
    assert!(Revisions::new(root, "HEAD", Some("."), false, &root.join(".local/results")).is_err());
    let revisions =
        Revisions::new(root, "HEAD", None, false, &root.join(".local/results")).unwrap();
    let baseline = revisions.baseline.root.clone();
    assert!(baseline.join(".git").is_file());
    assert!(
        run_git_capture(&baseline, &["branch", "--show-current"])
            .unwrap()
            .trim()
            .is_empty()
    );
    revisions.cleanup_worktrees(Ok(())).unwrap();
    assert!(!baseline.exists());

    let revisions = Revisions::new(root, "HEAD", None, true, &root.join(".local/results")).unwrap();
    let baseline = revisions.baseline.root.clone();
    revisions.cleanup_worktrees(Ok(())).unwrap();
    let supplied = Revisions::new(
        root,
        "HEAD",
        Some(&baseline.to_string_lossy()),
        false,
        &root.join(".local/results"),
    )
    .unwrap();
    assert!(!supplied.owned);
    assert!(
        supplied
            .cleanup_worktrees::<()>(Err("measurement failed".into()))
            .is_err()
    );
    assert!(baseline.exists());
    fs::write(baseline.join("source.txt"), "dirty").unwrap();
    assert!(
        Revisions::new(
            root,
            "HEAD",
            Some(&baseline.to_string_lossy()),
            false,
            &root.join(".local/results")
        )
        .is_err()
    );
    assert_eq!(
        fs::read_to_string(root.join("source.txt")).unwrap(),
        "working copy"
    );
    run_git_capture(
        root,
        &[
            "worktree",
            "remove",
            "--force",
            "--force",
            &baseline.to_string_lossy(),
        ],
    )
    .unwrap();
}

#[cfg(windows)]
#[test]
fn subprocess_failure_preserves_exit_code_and_captures_both_streams() {
    let directory = ioj_test_support::temp_dir("benchmark subprocess ");
    let log = directory.path().join("nested/process.log");
    let output = run_process_with_log(
        std::process::Command::new("cmd.exe").args([
            "/d",
            "/c",
            "echo output&echo diagnostic 1>&2&exit /b 17",
        ]),
        &log,
    )
    .unwrap();
    assert!(String::from_utf8_lossy(&output.stdout).contains("output"));
    assert!(String::from_utf8_lossy(&output.stderr).contains("diagnostic"));
    assert_eq!(
        fs::read_to_string(log).unwrap(),
        format!(
            "{}{}",
            String::from_utf8_lossy(&output.stdout),
            String::from_utf8_lossy(&output.stderr)
        )
    );
    let error = require_process_success(output).unwrap_err();
    assert_eq!(error.downcast_ref::<ProcessFailure>().unwrap().0, 17);
}
