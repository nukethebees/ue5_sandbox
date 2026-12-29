from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


class IojWorkflowTests(unittest.TestCase):
    source_dir: Path
    cmake: str
    build_dir: Path

    @unittest.skipUnless(os.name == "nt", "requires Windows batch files")
    def test_cook_with_spaces_in_paths(self) -> None:
        with tempfile.TemporaryDirectory(prefix="sandbox unreal cook ") as directory:
            fixture = Path(directory)
            (fixture / "CMakeLists.txt").write_text(
                'cmake_minimum_required(VERSION 4.4.2)\n'
                'project(UnrealCook NONE)\n'
                f'include("{self.source_dir.as_posix()}/cmake/unreal.cmake")\n'
                'set(IOJ_UPROJECT "Game Root/Game.uproject")\n'
                'set(UE_RUN_UAT_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/Engine Root/RunUAT.bat")\n'
                'add_unreal_build_cook_run_target(cook COMMENT "Cooking" ARGUMENTS -cook)\n',
                encoding="utf-8",
            )
            build = fixture / "build"
            self.run_cmake("-S", str(fixture), "-B", str(build), "-G", "Ninja")
            engine = fixture / "Engine Root"
            engine.mkdir()
            (engine / "RunUAT.bat").write_text(
                '@echo off\nif not "%~1"=="BuildCookRun" exit /b 1\n'
                'if not "%~2"=="-project=Game Root/Game.uproject" exit /b 2\n',
                encoding="ascii",
            )
            self.run_cmake("--build", str(build), "--target", "cook")

    def test_asan_runtime_staging(self) -> None:
        with tempfile.TemporaryDirectory(prefix="sandbox asan runtime ") as directory:
            fixture = Path(directory)
            (fixture / "CMakeLists.txt").write_text(
                'cmake_minimum_required(VERSION 4.4.2)\n'
                'project(AsanRuntime NONE)\n'
                'set(IOJ_ENABLE_ASAN TRUE)\n'
                'set(WIN32 TRUE)\n'
                'set(CMAKE_SIZEOF_VOID_P 8)\n'
                'set(IOJ_IS_CLANG_CL TRUE)\n'
                'set(IOJ_WITH_UNREAL FALSE)\n'
                'set(resource_directory "${CMAKE_BINARY_DIR}/resource")\n'
                'foreach(artifact IN ITEMS clang_rt.asan_dynamic-x86_64.dll\n'
                '    clang_rt.asan_dynamic-x86_64.lib clang_rt.asan_dynamic_runtime_thunk-x86_64.lib)\n'
                '  file(WRITE "${resource_directory}/lib/windows/${artifact}" "fixture")\n'
                'endforeach()\n'
                # Stub only compiler discovery; exercise the actual sanitizer target configuration.
                'function(execute_process)\n'
                '  cmake_parse_arguments(query "" "OUTPUT_VARIABLE;RESULT_VARIABLE" "" ${ARGN})\n'
                '  set(${query_OUTPUT_VARIABLE} "${resource_directory}" PARENT_SCOPE)\n'
                '  set(${query_RESULT_VARIABLE} 0 PARENT_SCOPE)\n'
                'endfunction()\n'
                f'add_subdirectory("{self.source_dir.as_posix()}/cmake/sanitizers" sanitizers)\n',
                encoding="utf-8",
            )
            build = fixture / "build"
            self.run_cmake("-S", str(fixture), "-B", str(build), "-G", "Ninja")
            runtime = build / "bin/clang_rt.asan_dynamic-x86_64.dll"
            self.assertFalse(runtime.exists(), "Configure must not stage build artifacts")
            self.run_cmake("--build", str(build), "--target", "stage-asan-runtime")
            self.assertEqual(runtime.read_text(), "fixture")
            runtime.unlink()
            self.run_cmake("--build", str(build), "--target", "stage-asan-runtime")
            self.assertEqual(runtime.read_text(), "fixture")

    def test_llvm_tool_discovery(self) -> None:
        with tempfile.TemporaryDirectory(prefix="sandbox llvm root ") as directory:
            fixture = Path(directory)
            llvm_root = fixture / "LLVM with spaces"
            (llvm_root / "bin").mkdir(parents=True)
            names = ("clang-cl", "clang", "clang-tidy", "clang-format", "run-clang-tidy",
                     "llvm-lib", "llvm-nm", "llvm-readobj")
            suffix = ".exe" if sys.platform == "win32" else ""
            for name in names:
                tool = llvm_root / "bin" / (name + suffix)
                tool.touch()
                tool.chmod(0o755)
            other_root = fixture / "Other LLVM"
            shutil.copytree(llvm_root, other_root)
            script = fixture / "verify.cmake"
            script.write_text(
                'cmake_minimum_required(VERSION 4.4.2)\n'
                f'include("{self.source_dir.as_posix()}/cmake/llvm_tools.cmake")\n'
                'if(DEFINED probe_name)\n'
                '  ioj_find_llvm_tool(selected "${probe_name}")\n'
                '  return()\n'
                'endif()\n'
                f'foreach(name IN ITEMS {" ".join(names)})\n'
                '  set(selected "old installation" CACHE FILEPATH "" FORCE)\n'
                '  ioj_find_llvm_tool(selected "${name}")\n'
                f'  if(NOT selected STREQUAL "{llvm_root.as_posix()}/bin/${{name}}{suffix}")\n'
                '    message(FATAL_ERROR "Wrong LLVM tool: ${selected}")\n'
                '  endif()\n'
                'endforeach()\n',
                encoding="utf-8",
            )
            for selection in ("environment", "path", "unsupported_cache"):
                with self.subTest(selection=selection):
                    environment = os.environ.copy()
                    environment.pop("LLVM_ROOT", None)
                    environment["PATH"] = str(other_root / "bin") + os.pathsep + environment["PATH"]
                    arguments: list[str] = []
                    if selection == "environment":
                        environment["LLVM_ROOT"] = str(fixture / "unused" / ".." / llvm_root.name)
                    else:
                        environment["PATH"] = str(llvm_root / "bin") + os.pathsep + environment["PATH"]
                        if selection == "unsupported_cache":
                            arguments.append(f"-DLLVM_ROOT:PATH={other_root.as_posix()}")
                    result = subprocess.run(
                        [self.cmake, *arguments, "-P", str(script)],
                        env=environment, capture_output=True, text=True,
                    )
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

            # Incomplete and invalid roots must not fall back to a complete PATH install.
            (llvm_root / "bin" / ("llvm-lib" + suffix)).unlink()
            environment = os.environ.copy()
            environment["PATH"] = str(other_root / "bin") + os.pathsep + environment["PATH"]
            for invalid_root in (llvm_root, fixture / "missing LLVM", Path("OFF")):
                with self.subTest(invalid_root=invalid_root):
                    environment["LLVM_ROOT"] = str(invalid_root)
                    result = subprocess.run(
                        [self.cmake, "-Dprobe_name=llvm-lib", "-P", str(script)],
                        env=environment, capture_output=True, text=True,
                    )
                    self.assertNotEqual(result.returncode, 0)

    @unittest.skipUnless(shutil.which("pwsh"), "requires PowerShell")
    def test_llvm_build_paths_follow_powershell_location(self) -> None:
        with tempfile.TemporaryDirectory(prefix="sandbox llvm paths ") as directory:
            result = subprocess.run([
                "pwsh", "-NoProfile", "-File",
                str(self.source_dir / "tools/llvm/tests/Test-BuildPaths.ps1"),
                "-FixtureRoot", directory,
            ], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    @unittest.skipUnless(shutil.which("pwsh"), "requires PowerShell")
    def test_each_ioj_source_directory_has_one_tidy_scope(self) -> None:
        scopes = json.loads((self.source_dir / ".clang-tidy-scopes.json").read_text())["scopes"]
        self.assertEqual(scopes.pop("ioj"), [])
        directories = (
            directory.name for directory in (self.source_dir / "ioj").iterdir()
            if directory.is_dir() and directory.name != "third_party"
            and next(directory.rglob("*.cpp"), None) is not None
        )
        self.assertCountEqual(
            [directory for group in scopes.values() for directory in group], directories
        )

    def test_developer_tools_are_separate_from_game_suites(self) -> None:
        def inventory(label: str) -> set[str]:
            result = subprocess.run(
                ["ctest", "--test-dir", str(self.build_dir), "--show-only=json-v1", "-L", f"^{label}$"],
                check=True, capture_output=True, text=True,
            )
            return {test["name"] for test in json.loads(result.stdout)["tests"]}

        tools = inventory("developer-tool")
        for label in ("ioj", "all"):
            with self.subTest(label=label):
                suite = inventory(label)
                self.assertTrue(suite)
                self.assertFalse(suite & tools)

    def run_cmake(self, *arguments: str) -> None:
        result = subprocess.run(
            [self.cmake, *arguments],
            check=False,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--source-dir", type=Path, required=True)
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--build-dir", type=Path, required=True)
    arguments, unittest_arguments = parser.parse_known_args()
    IojWorkflowTests.source_dir = arguments.source_dir.resolve()
    IojWorkflowTests.cmake = arguments.cmake
    IojWorkflowTests.build_dir = arguments.build_dir
    unittest.main(argv=[sys.argv[0], *unittest_arguments])
