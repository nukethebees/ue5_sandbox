import argparse
import hashlib
import json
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

            def build_with_violation(*args, diagnostic=r"-Wioj-bool-member\]"):
                failed = subprocess.run([self.cmake, "--build", str(build), *args], env=environment,
                                        capture_output=True, text=True)
                self.assertNotEqual(failed.returncode, 0, failed.stdout + failed.stderr)
                self.assertRegex(failed.stdout + failed.stderr, diagnostic)

            (root / "cmake").mkdir()
            shutil.copyfile(self.source_dir / "cmake/policy.cmake", root / "cmake/policy.cmake")
            shutil.copytree(self.source_dir / "cmake/tests/ioj_policy", root / "cmake/tests/ioj_policy")
            config = root / "tools/llvm/policy/restrictions.json"
            config.parent.mkdir(parents=True)
            shutil.copyfile(self.source_dir / "tools/llvm/policy/restrictions.json", config)

            source = root / "ioj"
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
            (source / "value.hpp").write_text("namespace fixture { struct Value { int number; }; }\n")
            header = source / "pch.hpp"
            header.write_text("""\
#pragma once
#include "system.hpp"
#include "value.hpp"
struct Prefix { fixture::Value value; };
""" + suppressed_field)
            (source / "probe.cpp").write_text("int read(fixture::Value const& value) { return value.number; }\n")
            module = self.source_dir / "cmake/compiler_cache.cmake"
            plain = source / "plain.cpp"
            plain.write_text('#include "value.hpp"\nfixture::Value plain_value;\n' + suppressed_field)
            (root / "CMakeLists.txt").write_text(f'''\
cmake_minimum_required(VERSION 4.4.2)
project(PchCache LANGUAGES CXX)
if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
  set(IOJ_IS_CLANG_CL TRUE)
else()
  set(IOJ_IS_CLANG_CL FALSE)
endif()
set(genex_cxx "$<COMPILE_LANGUAGE:CXX>")

set(msvc_cl "{msvc_compiler.as_posix()}")
include("{module.as_posix()}")
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(IOJ_POLICY {"ON" if self.policy else "OFF"} CACHE STRING "")
include(cmake/policy.cmake)
add_subdirectory(ioj)
''')
            (source / "CMakeLists.txt").write_text('''\
add_library(probe OBJECT probe.cpp)
target_precompile_headers(probe PRIVATE pch.hpp)
if(IOJ_POLICY_AVAILABLE)
  add_library(plain OBJECT plain.cpp)
  foreach(target IN ITEMS plain probe)
    target_link_libraries(${target} PRIVATE ioj::policy)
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
            outputs = [pch, next(build.rglob("probe.cpp.obj"))]
            if self.policy:
                outputs.append(next(build.rglob("plain.cpp.obj")))
            expected_objects = len(outputs)
            timestamps = [path.stat().st_mtime_ns for path in outputs]
            run(self.cmake, "--build", str(build))
            self.assertEqual([path.stat().st_mtime_ns for path in outputs], timestamps)

            log = root / "cache.log"
            offset = log.stat().st_size
            run(self.cmake, "--build", str(build), "--target", "clean")
            run(self.cmake, "--build", str(build))
            cached = log.read_text()[offset:]
            hits = cached.count("Result: direct_cache_hit") + cached.count("Result: preprocessed_cache_hit")
            self.assertEqual(hits, expected_objects, cached)

            if self.policy:
                # Only the JSON changes. Ninja must regenerate before either target can reuse cached results.
                original_config = config.read_bytes()
                restrictions = json.loads(original_config)
                restrictions["types"].append({"name": "fixture::Value"})
                config.write_text(json.dumps(restrictions), encoding="utf-8")
                for target, filename in (("plain", r"plain\.cpp"), ("probe", r"pch\.hpp")):
                    build_with_violation("--target", target, diagnostic=(
                        rf"{filename}.*error: use of type 'fixture::Value' requires explicit approval "
                        r"\[-Werror,-Wioj-restricted-types\]"))

                config.write_bytes(original_config)
                run(self.cmake, "--build", str(build))

                # A different, permitted configuration must miss all three warm cache entries.
                timestamps = [path.stat().st_mtime_ns for path in outputs]
                offset = log.stat().st_size
                restrictions["types"][-1] = {"name": "fixture::Unused"}
                config.write_text(json.dumps(restrictions), encoding="utf-8")
                run(self.cmake, "--build", str(build))
                for path, before in zip(outputs, timestamps):
                    self.assertGreater(path.stat().st_mtime_ns, before, path)
                changed = log.read_bytes()[offset:]
                self.assertEqual(changed.count(b"Result: cache_miss"), expected_objects, changed)

                # A pragma-only edit must invalidate both an ordinary object and the PCH.
                for path in (plain, header):
                    original = path.read_text()
                    path.write_text(original.replace('#pragma clang diagnostic ignored "-Wioj-bool-member"\n', ""))
                    build_with_violation()
                    path.write_text(original)
                    run(self.cmake, "--build", str(build))

            timestamp = pch.stat().st_mtime_ns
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
            self.assertGreater(pch.stat().st_mtime_ns, timestamp)
            replaced = log.read_text()[offset:]
            self.assertEqual(replaced.count("Result: cache_miss"), 2, replaced)
            self.assertNotIn("Result: direct_cache_hit", replaced)
            timestamp = pch.stat().st_mtime_ns
            run(self.cmake, "--build", str(build))
            self.assertEqual(pch.stat().st_mtime_ns, timestamp)

            if self.policy:
                (source / "probe.cpp").write_text("struct PchConsumer { bool value; };\n")
                run(self.cmake, "-S", str(root), "-B", str(build), "-DIOJ_POLICY=OFF")
                run(self.cmake, "--build", str(build))
                run(self.cmake, "-S", str(root), "-B", str(build), "-DIOJ_POLICY=AUTO")
                build_with_violation()
                run(self.cmake, "-S", str(root), "-B", str(build), "-DIOJ_POLICY_WARNINGS_AS_ERRORS=OFF",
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
