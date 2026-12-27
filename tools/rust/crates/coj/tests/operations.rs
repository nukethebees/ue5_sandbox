#[path = "support/mod.rs"]
mod support;
use std::{fs, path::Path, process::Command};
use support::coj;

fn repository() -> ioj_test_support::TempDir {
    let directory = ioj_test_support::temp_dir("coj operations ");
    let init = support::command("git", directory.path())
        .args(["init", "--quiet"])
        .output()
        .unwrap();
    assert!(init.status.success(), "{init:?}");
    directory
}

fn configured(root: &Path) -> std::path::PathBuf {
    fs::write(
        root.join("CMakeLists.txt"),
        r#"
cmake_minimum_required(VERSION 3.25)
project(Operations NONE)
add_custom_target(probe ALL COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_BINARY_DIR}/probe.stamp")
"#,
    )
    .unwrap();
    let build = root.join("configured build");
    assert!(
        Command::new("cmake")
            .arg("-S")
            .arg(root)
            .arg("-B")
            .arg(&build)
            .args(["-G", "Ninja"])
            .output()
            .unwrap()
            .status
            .success()
    );
    build
}

#[test]
fn tidy_passes_policy_and_workers_without_building_checked_in_fixtures() {
    let directory = repository();
    let root = directory.path();
    let build = configured(root);
    fs::create_dir(root.join("ioj")).unwrap();
    fs::write(
        root.join(".clang-tidy-scopes.json"),
        include_str!("../../../../../.clang-tidy-scopes.json"),
    )
    .unwrap();
    fs::write(build.join("compile_commands.json"), "[]").unwrap();
    let llvm = root.join("LLVM Root");
    fs::create_dir_all(llvm.join("bin")).unwrap();
    fs::write(
        llvm.join("bin/run-clang-tidy"),
        r#"
import pathlib,sys,re,os
args=sys.argv[1:]
assert args[:2] == ['-quiet', '-clang-tidy-binary']
checks=os.environ['EXPECTED_CHECKS']
assert [a for a in args if a.startswith('-checks=')]==(['-checks='+checks] if checks else [])
build=pathlib.Path(args[args.index('-p')+1])
assert args[args.index('-j')+1]=='3'
assert pathlib.Path.cwd().name=='ioj'
pattern = re.compile(args[-1])
ioj = pathlib.Path.cwd().as_posix()
full = os.environ['EXPECTED_SCOPE'] == 'ioj'
for sep in ('/', '\\'):
    def selected(relative):
        return pattern.search(f'{ioj}/{relative}'.replace('/', sep)) is not None
    assert selected('lispb/src/a.cpp')
    for path in ('core_extra/a.cpp', 'lispb_extra/a.cpp', 'app/main.cpp',
                 'core/src/generated/example.cpp', 's7/third_party/s7_sandbox.cpp'):
        assert selected(path) == full, path
    for path in ('third_party/a.cpp', 's7/third_party/s7/s7.cpp', 'lispb/include/a.h'):
        assert not selected(path), path
    assert not pattern.search(str(pathlib.Path.cwd().parent / 'tools' / 'a.cpp').replace(os.sep, sep))
assert not list(build.glob('*.stamp'))
print('runner log')
raise SystemExit(23)
"#,
    )
    .unwrap();
    for (scope, checks) in [("ioj", None), ("lispb", Some("-clang-analyzer-*"))] {
        let output = coj(root)
            .args(["tidy", "--scope", scope, "--jobs", "3", "--build-dir"])
            .arg(&build)
            .args(checks.map(|value| format!("--checks={value}")))
            .env("EXPECTED_CHECKS", checks.unwrap_or_default())
            .env("EXPECTED_SCOPE", scope)
            .env(
                "PATH",
                std::env::join_paths(
                    std::iter::once(llvm.join("bin"))
                        .chain(std::env::split_paths(&std::env::var_os("PATH").unwrap())),
                )
                .unwrap(),
            )
            .output()
            .unwrap();
        assert_eq!(output.status.code(), Some(23), "{output:?}");
        assert!(String::from_utf8_lossy(&output.stdout).contains("runner log"));
    }
    assert!(!build.join("probe.stamp").exists());
}
