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
    fs::write(root.join("CMakeLists.txt"), r#"
cmake_minimum_required(VERSION 3.25)
project(Operations NONE)
foreach(target IN ITEMS editor compile-space-dust-material)
  add_custom_target(${target} COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_BINARY_DIR}/${target}.stamp")
endforeach()
"#).unwrap();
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
fn presets_run_from_nested_directory_without_cmake() {
    let directory = repository();
    let root = directory.path();
    fs::create_dir_all(root.join("cmake/presets")).unwrap();
    fs::write(root.join("cmake/presets/generate.py"),
        "import pathlib,sys\npathlib.Path('checked' if '--check' in sys.argv else 'generated').touch()\n").unwrap();
    for args in [vec!["presets"], vec!["presets", "--check"]] {
        let output = coj(root)
            .args(args)
            .current_dir(root.join("cmake"))
            .output()
            .unwrap();
        assert!(output.status.success(), "{output:?}");
    }
    assert!(root.join("checked").is_file());
    assert!(root.join("generated").is_file());
    assert!(!root.join("out").exists());
}

#[test]
fn benchmark_builds_revision_local_host_then_forwards_arguments_and_exit_code() {
    let directory = repository();
    let root = directory.path();
    fs::write(root.join("CMakePresets.json"), r#"{
        "version":6,"configurePresets":[{"name":"native","generator":"Ninja","binaryDir":"${sourceDir}/out/build/native"}],
        "buildPresets":[{"name":"native","configurePreset":"native"}]
    }"#).unwrap();
    let executable = env!("CARGO_BIN_EXE_coj").replace('\\', "/");
    let suffix = if cfg!(windows) { ".exe" } else { "" };
    fs::write(root.join("CMakeLists.txt"), format!(r#"
cmake_minimum_required(VERSION 3.25)
project(BenchmarkHost NONE)
add_custom_target(benchmark-tools-host
  COMMAND "${{CMAKE_COMMAND}}" -E make_directory "${{CMAKE_BINARY_DIR}}/rust-tools/release"
  COMMAND "${{CMAKE_COMMAND}}" -E copy "{executable}" "${{CMAKE_BINARY_DIR}}/rust-tools/release/benchmark-tools{suffix}"
  COMMAND "${{CMAKE_COMMAND}}" -E touch "${{CMAKE_BINARY_DIR}}/built")
"#)).unwrap();
    let output = coj(root).args(["benchmark", "--version"]).output().unwrap();
    assert!(output.status.success(), "{output:?}");
    assert!(
        String::from_utf8_lossy(&output.stdout)
            .contains(concat!("coj ", env!("CARGO_PKG_VERSION")))
    );
    assert!(root.join("out/build/native/built").is_file());
    let output = coj(root)
        .args(["benchmark", "invalid-operation"])
        .output()
        .unwrap();
    assert_eq!(output.status.code(), Some(2));
}

#[test]
fn tidy_passes_policy_and_workers_without_building_checked_in_fixtures() {
    let directory = repository();
    let root = directory.path();
    let build = configured(root);
    fs::create_dir(root.join("native")).unwrap();
    fs::write(
        root.join(".clang-tidy-scopes.json"),
        include_str!("../../../../../.clang-tidy-scopes.json"),
    )
    .unwrap();
    fs::write(build.join("compile_commands.json"), "[]").unwrap();
    let llvm = root.join("LLVM Root");
    fs::create_dir_all(llvm.join("bin")).unwrap();
    fs::write(llvm.join("bin/clang-tidy.exe"), "fixture").unwrap();
    fs::write(
        llvm.join("bin/run-clang-tidy.py"),
        r#"
import pathlib,sys,re,os
args=sys.argv[1:]
assert args[:2] == ['-quiet', '-clang-tidy-binary']
checks=os.environ['EXPECTED_CHECKS']
assert [a for a in args if a.startswith('-checks=')]==(['-checks='+checks] if checks else [])
build=pathlib.Path(args[args.index('-p')+1])
assert args[args.index('-j')+1]=='3'
assert pathlib.Path.cwd().name=='native'
pattern = re.compile(args[-1])
native = pathlib.Path.cwd().as_posix()
full = os.environ['EXPECTED_SCOPE'] == 'native'
for sep in ('/', '\\'):
    def selected(relative):
        return pattern.search(f'{native}/{relative}'.replace('/', sep)) is not None
    for path in ('lispb/src/a.cpp', 'lispb/slate/tests/compile/main.cpp'):
        assert selected(path), path
    for path in ('core_extra/a.cpp', 'lispb_extra/a.cpp', 'player/main.cpp',
                 'core/src/generated/example.cpp', 's7/third_party/s7_sandbox.cpp'):
        assert selected(path) == full, path
    for path in ('third_party/a.cpp', 's7/third_party/s7/s7.cpp', 'lispb/include/a.h',
                 'lispb/tests/compile_fixture/unsupported_reader.cpp',
                 'lispb/tests/compile_fixture/rejected_leaf.cpp',
                 'core/tests/structural_diff_reject_unsupported.cpp'):
        assert not selected(path), path
    assert not pattern.search(str(pathlib.Path.cwd().parent / 'tools' / 'a.cpp').replace(os.sep, sep))
assert not list(build.glob('*.stamp'))
print('runner log')
raise SystemExit(23)
"#,
    )
    .unwrap();
    for (scope, checks, log) in [
        ("native", None, "clang-tidy.log"),
        ("lispb", Some("-clang-analyzer-*"), "clang-tidy-lispb.log"),
    ] {
        let output = coj(root)
            .args(["tidy", "--scope", scope, "--jobs", "3", "--build-dir"])
            .arg(&build)
            .args(checks.map(|value| format!("--checks={value}")))
            .env("EXPECTED_CHECKS", checks.unwrap_or_default())
            .env("EXPECTED_SCOPE", scope)
            .env("LLVM_ROOT", &llvm)
            .output()
            .unwrap();
        assert_eq!(output.status.code(), Some(23), "{output:?}");
        assert!(
            fs::read_to_string(build.join(log))
                .unwrap()
                .contains("runner log")
        );
    }
    assert!(!build.join("editor.stamp").exists());
}

#[cfg(windows)]
#[test]
fn unreal_routes_builds_arguments_order_and_failure_without_engine() {
    let directory = repository();
    let root = directory.path();
    let build = configured(root);
    let editor = root.join("fake editor.cmd");
    fs::write(
        &editor,
        format!(
            "@echo off\nif not exist \"{}\" exit /b 40\necho %*>>\"{}\"\nexit /b 0\n",
            build.join("editor.stamp").display(),
            root.join("invocations.txt").display()
        ),
    )
    .unwrap();
    fs::write(
        build.join("unreal-paths.json"),
        serde_json::to_vec(&serde_json::json!({
            "editor":editor,"editor_cmd":editor,"project":root.join("unreal/Sandbox.uproject"),
            "staged_executable":editor,"staged_directory":root,
        }))
        .unwrap(),
    )
    .unwrap();
    for arguments in [
        vec!["editor", "--wait-for-debugger"],
        vec!["unreal", "generate-scripted-level-assets"],
        vec!["unreal", "generate-world-soft-target-assets"],
        vec!["unreal", "generate-space-dust-material"],
    ] {
        let result = coj(root)
            .args(arguments)
            .arg("--build-dir")
            .arg(&build)
            .output()
            .unwrap();
        assert!(result.status.success(), "{result:?}");
    }
    let text = fs::read_to_string(root.join("invocations.txt")).unwrap();
    assert!(text.contains("bEnabled=False"));
    assert!(text.contains("-WaitForDebugger"));
    assert!(text.replace('\\', "/").contains("unreal/Intermediate/MaterialGen/SoftTargetWorld.smat"));
    assert!(
        text.find("SoftTargetWorld.smat").unwrap()
            < text.find("-run=GenerateWorldSoftTargetAssets").unwrap()
    );
    assert!(text.contains("-nullrhi"));
    assert!(!text.to_ascii_lowercase().contains("-ddc"));
    assert!(!text.contains("LocalDataCachePath"));
    assert!(build.join("compile-space-dust-material.stamp").is_file());
    fs::write(&editor, "@exit /b 29\n").unwrap();
    let result = coj(root)
        .args(["run-staged", "--build-dir"])
        .arg(&build)
        .output()
        .unwrap();
    assert_eq!(result.status.code(), Some(29));
    fs::remove_file(build.join("editor.stamp")).unwrap();
    let result = coj(root)
        .args(["run-staged", "--build-dir"])
        .arg(&build)
        .output()
        .unwrap();
    assert_eq!(result.status.code(), Some(29));
    assert!(!build.join("editor.stamp").exists());
}

#[cfg(windows)]
#[test]
fn project_files_support_both_engine_layouts_without_configure() {
    let directory = repository();
    let root = directory.path();
    let engine = root.join("Engine Root");
    let scripts = engine.join("Engine/Build/BatchFiles");
    fs::create_dir_all(&scripts).unwrap();
    let script = format!(
        "@echo %* >\"{}\"\n@echo %IOJ_NATIVE_TOOLCHAIN% >>\"{}\"\n@exit /b 0\n",
        root.join("args.txt").display(),
        root.join("args.txt").display()
    );
    fs::write(scripts.join("Build.bat"), &script).unwrap();
    for source in [false, true] {
        let project = if source {
            root.join("unreal/Sandbox.uproject")
        } else {
            root.join("Sandbox.uproject")
        };
        fs::create_dir_all(project.parent().unwrap()).unwrap();
        fs::write(&project, "{}").unwrap();
        if source {
            fs::write(scripts.join("GenerateProjectFiles.bat"), &script).unwrap();
        }
        let result = coj(root)
            .args(["unreal", "project-files"])
            .env("UE_ROOT", &engine)
            .output()
            .unwrap();
        assert!(result.status.success(), "{result:?}");
        let text = fs::read_to_string(root.join("args.txt")).unwrap();
        assert_eq!(text.contains("-ProjectFiles"), !source);
        assert!(text.replace('\\', "/").contains(&project.to_string_lossy().replace('\\', "/")));
        assert!(text.contains("-Game -WaitMutex"));
        assert!(text.contains("clang-cl"));
        assert!(!root.join("out").exists());
        fs::remove_file(project).unwrap();
    }
}
