mod support;
use ioj_test_support::TempDir;
use std::fs;
use std::process::Output;

fn git(repo: &TempDir, args: &[&str]) -> String {
    let output = support::command("git", repo.path())
        .args(args)
        .output()
        .unwrap();
    assert!(output.status.success(), "{args:?}: {output:?}");
    String::from_utf8(output.stdout).unwrap()
}

fn fixture() -> TempDir {
    let repo = ioj_test_support::temp_dir("coj format ");
    git(&repo, &["init", "-q"]);
    git(&repo, &["config", "user.name", "Test"]);
    git(&repo, &["config", "user.email", "test@example.invalid"]);
    git(&repo, &["config", "core.autocrlf", "false"]);
    fs::create_dir_all(repo.path().join("src/generated")).unwrap();
    fs::write(
        repo.path().join(".code-format.json"),
        r#"{"Roots":["src"],"Extensions":[".cpp"],"ExcludedComponents":["generated"]}"#,
    )
    .unwrap();
    fs::write(
        repo.path().join(".clang-format"),
        "BasedOnStyle: LLVM\nIndentWidth: 4\nLineEnding: LF\n",
    )
    .unwrap();
    fs::write(repo.path().join("src/base.cpp"), "int base;\n").unwrap();
    git(&repo, &["add", "."]);
    git(&repo, &["commit", "-qm", "format fixture"]);
    repo
}

fn format(repo: &TempDir, args: &[&str]) -> Output {
    support::coj(repo.path())
        .arg("format")
        .args(args)
        .output()
        .unwrap()
}

fn write(repo: &TempDir, path: &str) {
    fs::write(repo.path().join(path), "int  foo( ){return  1;}\r\n").unwrap();
}

#[test]
fn changed_formats_modified_staged_and_untracked_files_from_nested_directory() {
    let repo = fixture();
    for path in [
        "src/base.cpp",
        "src/staged.cpp",
        "src/new file.cpp",
        "src/generated/skip.cpp",
        "outside.cpp",
        "src/skip.txt",
    ] {
        write(&repo, path);
    }
    git(&repo, &["add", "src/staged.cpp"]);
    let output = support::coj(repo.path())
        .current_dir(repo.path().join("src"))
        .args(["format", "--changed", "--jobs", "2", "--verbose"])
        .output()
        .unwrap();
    assert!(output.status.success(), "{output:?}");
    for path in ["src/base.cpp", "src/staged.cpp", "src/new file.cpp"] {
        assert_eq!(
            fs::read_to_string(repo.path().join(path)).unwrap(),
            "int foo() { return 1; }\n"
        );
    }
    for path in ["src/generated/skip.cpp", "outside.cpp", "src/skip.txt"] {
        assert!(
            fs::read_to_string(repo.path().join(path))
                .unwrap()
                .contains("int  foo")
        );
    }
    assert!(String::from_utf8_lossy(&output.stdout).contains("Successfully formatted 3 files"));
    assert!(!String::from_utf8_lossy(&output.stdout).contains(&repo.path().display().to_string()));
}

#[test]
fn default_and_all_skip_ignored_source_files() {
    for arguments in [vec![], vec!["--all"]] {
        let repo = fixture();
        fs::write(repo.path().join(".gitignore"), "src/ignored.cpp\n").unwrap();
        write(&repo, "src/ignored.cpp");
        let output = format(&repo, &arguments);
        assert!(output.status.success(), "{output:?}");
        assert_eq!(
            fs::read_to_string(repo.path().join("src/ignored.cpp")).unwrap(),
            "int  foo( ){return  1;}\r\n"
        );
    }
}

#[test]
fn deleted_and_renamed_sources_are_selected_correctly() {
    let repo = fixture();
    git(&repo, &["mv", "src/base.cpp", "src/renamed.cpp"]);
    let output = format(&repo, &["--changed", "--verbose"]);
    assert!(output.status.success(), "{output:?}");
    assert!(String::from_utf8_lossy(&output.stdout).contains("renamed.cpp"));
    git(&repo, &["rm", "-f", "src/renamed.cpp"]);
    assert!(format(&repo, &["--changed"]).status.success());
}

#[test]
fn formatter_failure_reports_relative_path_and_does_not_restage() {
    let repo = fixture();
    write(&repo, "src/base.cpp");
    git(&repo, &["add", "src/base.cpp"]);
    let index = git(&repo, &["show", ":src/base.cpp"]);
    fs::write(
        repo.path().join(".clang-format"),
        "InvalidOptionForTest: true\n",
    )
    .unwrap();
    let output = format(&repo, &["--changed"]);
    assert!(!output.status.success());
    let error = String::from_utf8_lossy(&output.stderr);
    assert!(error.contains("ERROR formatting src"), "{error}");
    assert!(error.contains("base.cpp"));
    assert_eq!(git(&repo, &["show", ":src/base.cpp"]), index);
}

#[test]
fn repository_root_policy_handles_changed_files_and_extension_case() {
    let repo = fixture();
    fs::write(
        repo.path().join(".code-format.json"),
        r#"{"Roots":["."],"Extensions":[".CPP"],"ExcludedComponents":["generated"]}"#,
    )
    .unwrap();
    write(&repo, "src/base.cpp");
    let output = format(&repo, &["--changed"]);
    assert!(output.status.success(), "{output:?}");
    assert_eq!(
        fs::read_to_string(repo.path().join("src/base.cpp")).unwrap(),
        "int foo() { return 1; }\n"
    );
}

#[test]
fn format_runs_clang_before_requesting_worktree_lispb() {
    let repo = fixture();
    fs::write(
        repo.path().join(".code-format.json"),
        r#"{"Roots":["src"],"Extensions":[".cpp",".lispb"],"ExcludedComponents":["generated"]}"#,
    )
    .unwrap();
    let source = repo.path().join("src/embedded.cpp");
    fs::write(&source, "auto   value=R\"lispb(( x ))lispb\";\n").unwrap();

    let expect_missing_lispb = || {
        let output = format(&repo, &[]);
        assert!(!output.status.success(), "{output:?}");
        let error = String::from_utf8_lossy(&output.stderr).replace('\\', "/");
        assert!(error.contains("/out/host-tools/bin/lispb.exe"), "{error}");
    };
    expect_missing_lispb();
    let formatted = fs::read_to_string(&source).unwrap();
    assert!(formatted.contains("auto value = R\"lispb("), "{formatted}");

    fs::remove_file(source).unwrap();
    fs::write(repo.path().join("src/input.lispb"), "( x )\n").unwrap();
    expect_missing_lispb();
}
