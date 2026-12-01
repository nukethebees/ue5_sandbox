import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class CompilerCacheTests(unittest.TestCase):
    def test_pch_cache_reuse_and_in_place_compiler_replacement(self):
        with tempfile.TemporaryDirectory(prefix="pch-cache-") as directory:
            root = Path(directory)
            compiler = root / Path(self.compiler).name
            shutil.copy2(self.compiler, compiler)
            msvc_compiler = root / "cl.exe"
            shutil.copy2(self.msvc_compiler, msvc_compiler)
            (root / "ccache.conf").write_text("")
            environment = os.environ.copy()
            environment.pop("CCACHE_DISABLE", None)
            environment["CCACHE_DIR"] = str(root / "cache")
            environment["CCACHE_CONFIGPATH"] = str(root / "ccache.conf")
            environment["CCACHE_LOGFILE"] = str(root / "cache.log")

            def run(*command):
                result = subprocess.run(command, env=environment, capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                return result.stdout + result.stderr

            def build_with_violation():
                failed = subprocess.run([self.cmake, "--build", str(build)], env=environment,
                                        capture_output=True, text=True)
                self.assertNotEqual(failed.returncode, 0, failed.stdout + failed.stderr)
                self.assertIn("-Wioj-bool-member]", failed.stdout + failed.stderr)

            source = root / "native"
            source.mkdir()
            (source / "system.hpp").write_text("""\
#pragma clang system_header
struct External { bool value; };
""")
            suppressed_field = """\
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct HeaderStatus { bool value; };
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
"""
            header = source / "pch.hpp"
            header.write_text("""\
#pragma once
#include "system.hpp"
struct Value { int number; };
""" + suppressed_field)
            (source / "probe.cpp").write_text("int read(Value const& value) { return value.number; }\n")
            module = self.source_dir / "cmake/compiler_cache.cmake"
            plain = source / "plain.cpp"
            plain.write_text(suppressed_field)
            (root / "CMakeLists.txt").write_text(f'''\
cmake_minimum_required(VERSION 4.4.2)
project(PchCache LANGUAGES CXX)
set(msvc_cl "{msvc_compiler.as_posix()}")
include("{module.as_posix()}")
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(IOJ_NATIVE_POLICY {"ON" if self.policy else "OFF"} CACHE STRING "")
include("{self.source_dir.as_posix()}/cmake/native_policy.cmake")
add_subdirectory(native)
''')
            (source / "CMakeLists.txt").write_text('''\
add_library(probe OBJECT probe.cpp)
target_precompile_headers(probe PRIVATE pch.hpp)
if(IOJ_NATIVE_POLICY_AVAILABLE)
  add_library(plain OBJECT plain.cpp)
  foreach(target IN ITEMS plain probe)
    target_link_libraries(${target} PRIVATE ioj::native_policy)
    target_compile_features(${target} PRIVATE cxx_std_20)
  endforeach()
endif()
''')
            build = root / "build"
            run(self.cmake, "-S", str(root), "-B", str(build), "-G", "Ninja",
                f"-DCMAKE_CXX_COMPILER={compiler}", f"-DCMAKE_AR={self.archiver}",
                "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY",
                "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache;compiler_check=content;sloppiness=pch_defines,time_macros")
            run(self.cmake, "--build", str(build))
            pch = next(build.rglob("*.pch"))
            timestamp = pch.stat().st_mtime_ns
            expected_objects = 3 if self.policy else 2
            run(self.cmake, "--build", str(build))
            self.assertEqual(pch.stat().st_mtime_ns, timestamp)

            log = root / "cache.log"
            offset = log.stat().st_size
            run(self.cmake, "--build", str(build), "--target", "clean")
            run(self.cmake, "--build", str(build))
            cached = log.read_text()[offset:]
            hits = cached.count("Result: direct_cache_hit") + cached.count("Result: preprocessed_cache_hit")
            self.assertEqual(hits, expected_objects, cached)

            if self.policy:
                # A pragma-only edit must invalidate both an ordinary object and the PCH.
                for path in (plain, header):
                    original = path.read_text()
                    path.write_text(original.replace('#pragma clang diagnostic ignored "-Wioj-bool-member"\n', ""))
                    build_with_violation()
                    path.write_text(original)
                    run(self.cmake, "--build", str(build))

            old_hash = hashlib.sha256(compiler.read_bytes()).hexdigest()
            version = run(str(compiler), "--version")
            with compiler.open("ab") as output:
                output.write(b"\0IOJ compiler identity regression\0")
            new_hash = hashlib.sha256(compiler.read_bytes()).hexdigest()
            self.assertNotEqual(old_hash, new_hash)
            self.assertEqual(run(str(compiler), "--version"), version)
            offset = log.stat().st_size
            # Build without an explicit configure or clean after replacing the compiler.
            run(self.cmake, "--build", str(build))
            rules = (build / "build.ninja").read_text()
            self.assertIn(f"IOJ_PCH_COMPILER_SHA256={new_hash}", rules)
            self.assertNotIn(f"IOJ_PCH_COMPILER_SHA256={old_hash}", rules)
            if self.policy:
                self.assertIn(f"IOJ_POLICY_COMPILER_SHA256={new_hash}", rules)
                self.assertNotIn(f"IOJ_POLICY_COMPILER_SHA256={old_hash}", rules)
            self.assertGreater(pch.stat().st_mtime_ns, timestamp)
            replaced = log.read_text()[offset:]
            self.assertEqual(replaced.count("Result: cache_miss"), expected_objects, replaced)
            self.assertNotIn("Result: direct_cache_hit", replaced)

            timestamp = pch.stat().st_mtime_ns
            old_msvc_hash = hashlib.sha256(msvc_compiler.read_bytes()).hexdigest()
            with msvc_compiler.open("ab") as output:
                output.write(b"\0IOJ MSVC compatibility identity regression\0")
            new_msvc_hash = hashlib.sha256(msvc_compiler.read_bytes()).hexdigest()
            self.assertNotEqual(old_msvc_hash, new_msvc_hash)
            offset = log.stat().st_size
            run(self.cmake, "--build", str(build))
            rules = (build / "build.ninja").read_text()
            self.assertIn(f"IOJ_PCH_MSVC_SHA256={new_msvc_hash}", rules)
            self.assertNotIn(f"IOJ_PCH_MSVC_SHA256={old_msvc_hash}", rules)
            self.assertGreater(pch.stat().st_mtime_ns, timestamp)
            replaced = log.read_text()[offset:]
            self.assertEqual(replaced.count("Result: cache_miss"), 2, replaced)
            self.assertNotIn("Result: direct_cache_hit", replaced)
            timestamp = pch.stat().st_mtime_ns
            run(self.cmake, "--build", str(build))
            self.assertEqual(pch.stat().st_mtime_ns, timestamp)

            if self.policy:
                (source / "probe.cpp").write_text("struct PchConsumer { bool value; };\n")
                run(self.cmake, "-S", str(root), "-B", str(build), "-DIOJ_NATIVE_POLICY=OFF")
                run(self.cmake, "--build", str(build))
                run(self.cmake, "-S", str(root), "-B", str(build), "-DIOJ_NATIVE_POLICY=AUTO")
                build_with_violation()
                run(self.cmake, "-S", str(root), "-B", str(build), "-DIOJ_NATIVE_POLICY_WARNINGS_AS_ERRORS=OFF",
                    "-DCMAKE_COMPILE_WARNING_AS_ERROR=ON")
                output = run(self.cmake, "--build", str(build))
                self.assertRegex(output, r"warning: [^\n]*\[-Wioj-bool-member\]")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--source-dir", type=Path, required=True)
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--compiler", required=True)
    parser.add_argument("--msvc-compiler", required=True)
    parser.add_argument("--archiver", required=True)
    parser.add_argument("--policy", action="store_true")
    arguments = parser.parse_args()
    CompilerCacheTests.source_dir = arguments.source_dir.resolve()
    CompilerCacheTests.cmake = arguments.cmake
    CompilerCacheTests.compiler = arguments.compiler
    CompilerCacheTests.msvc_compiler = arguments.msvc_compiler
    CompilerCacheTests.archiver = arguments.archiver
    CompilerCacheTests.policy = arguments.policy
    unittest.main(argv=[__file__])
