"""Replay first-party compilation database entries for coj policy."""

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import ctypes
from ctypes import wintypes
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys


POLICY_CONFIG = Path(__file__).resolve().with_name("restrictions.json")


def split_command(command):
    if os.name != "nt":
        return shlex.split(command)
    # CMake quotes commands according to the native driver convention, including
    # arguments such as -imsvc"C:\Program Files\...".
    split = ctypes.windll.shell32.CommandLineToArgvW
    split.argtypes = (wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_int))
    split.restype = ctypes.POINTER(wintypes.LPWSTR)
    count = ctypes.c_int()
    argv = split(command, ctypes.byref(count))
    if not argv:
        raise OSError("Cannot decode compilation database command")
    try:
        return argv[:count.value]
    finally:
        ctypes.windll.kernel32.LocalFree.argtypes = (ctypes.c_void_p,)
        ctypes.windll.kernel32.LocalFree(argv)


def expand_arguments(arguments, directory, active=()):
    for argument in arguments:
        if argument.startswith("@"):
            path = (directory / argument[1:]).resolve()
            if path in active:
                raise ValueError(f"cyclic response file: {path}")
            data = path.read_bytes()
            encoding = "utf-16" if data.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
            # Prepend an executable because Windows parses argv[0] differently.
            tokens = split_command("clang " + " ".join(data.decode(encoding).splitlines()))[1:]
            yield from expand_arguments(tokens, directory, (*active, path))
        else:
            yield argument


def syntax_arguments(entry, build, source_root, self_check_compiler=None):
    directory = Path(entry["directory"])
    argv = entry.get("arguments") or split_command(entry["command"])
    arguments = iter(expand_arguments(argv, directory))
    compiler = next(arguments)
    if Path(compiler).stem.lower() in ("ccache", "sccache"):
        compiler = next(arg for arg in arguments if not re.match(r"^[a-z_]+=", arg))
    cl = Path(compiler).stem.lower() == "clang-cl" or "--driver-mode=cl" in argv
    result = [str(self_check_compiler or compiler), "-Wioj-policy", "-Werror=ioj-architecture",
              "-Werror=ioj-naming"]
    generated = {directory / "ioj", build / "ioj"}
    inputs = []
    for arg in arguments:
        if arg == "--":
            inputs = [arg, *arguments]
            break
        if arg == "-Xclang":
            option = next(arguments)
            if option == "-emit-pch":
                continue
            if option in ("-add-plugin", "-plugin-arg-ioj-policy", "-include-pch",
                          "-dependency-file", "-serialize-diagnostic-file"):
                if next(arguments) != "-Xclang":
                    raise ValueError(f"missing -Xclang value for {option}")
                value = next(arguments)
                if option == "-add-plugin" and value != "ioj-policy":
                    result.extend((arg, option, "-Xclang", value))
                if option == "-plugin-arg-ioj-policy" and not self_check_compiler:
                    if value.startswith("generated-root="):
                        generated.add(directory / value.removeprefix("generated-root="))
                    elif not value.startswith(("native-root=", "config=", "config-sha256=")):
                        result.extend((arg, option, "-Xclang", value))
                continue
            result.extend((arg, option))
            continue

        # Keep /FI (forced textual include) when dropping CMake's PCH.
        if arg.startswith(("/Yu", "/Yc", "-Yu", "-Yc")):
            continue
        if arg[:3] in ("/Fo", "-Fo", "/Fd", "-Fd", "/Fp", "-Fp", "/Fa", "-Fa", "/Fi", "-Fi"):
            if len(arg) == 3:
                next(arguments)
            continue
        # clang-cl uses unprefixed -MD and -MT to select the runtime library.
        driver_arg = arg.removeprefix("/clang:").removeprefix("-clang:")
        if cl and arg in ("-MD", "-MT", "-MDd", "-MTd"):
            result.append(arg)
        elif driver_arg in ("-o", "-MF", "-MT", "-MQ", "-MJ", "-include-pch", "-dependency-file",
                            "-serialize-diagnostics", "--serialize-diagnostics", "/sourceDependencies"):
            next(arguments)
        elif driver_arg in ("-c", "/c", "-S", "-M", "-MM", "-MD", "-MMD", "-MP", "-MG", "/showIncludes"):
            continue
        elif not driver_arg.startswith(("-MF", "-MT", "-MQ", "-MJ", "-ftime-trace", "-save-temps", "--save-temps")):
            result.append(arg)

    result.extend(("-fsyntax-only", "-ferror-limit=0", "-Xclang", "-add-plugin", "-Xclang", "ioj-policy"))
    options = [f"config={POLICY_CONFIG}", f"native-root={source_root}"]
    if not self_check_compiler:
        options.extend(f"generated-root={path}" for path in sorted(generated))
    for option in options:
        result.extend(("-Xclang", "-plugin-arg-ioj-policy", "-Xclang", option))
    return result + inputs


def run_entry(entry, build, source_root, compiler):
    command = syntax_arguments(entry, build, source_root, compiler)
    return subprocess.run(command, cwd=entry["directory"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)


def source_path(entry):
    return Path(os.path.abspath(os.path.join(entry["directory"], entry["file"])))


def policy_implementation_commands(database, root):
    sources = {path: [] for path in root.glob("*.cpp")}
    if not sources:
        raise ValueError(f"no policy implementation sources in {root}")
    for entry in database:
        source = source_path(entry)
        if source in sources:
            sources[source].append(entry)
    for path, commands in sources.items():
        if len(commands) != 1:
            raise ValueError(f"expected one compilation command for {path}, found {len(commands)}")
    return [commands[0] for commands in sources.values()]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--source-filter")
    mode.add_argument("--self-check-compiler", type=Path,
                      help="check the policy implementation with the freshly built compiler")
    parser.add_argument("--jobs", type=int, default=0)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    database = json.loads((build / "compile_commands.json").read_text(encoding="utf-8-sig"))
    compiler = None
    if args.self_check_compiler:
        compiler = args.self_check_compiler.absolute()
        if not compiler.is_file():
            raise ValueError(f"missing self-check compiler: {compiler}")
        source_root = Path(__file__).resolve().parent
        selected = policy_implementation_commands(database, source_root)
    else:
        source_root = Path.cwd() / "ioj"
        pattern = re.compile(args.source_filter, re.IGNORECASE if os.name == "nt" else 0)
        selected = [entry for entry in database
                    if pattern.search(str(source_path(entry)))]
        if not selected:
            raise ValueError("no translation units matched this scope; use a non-unity audit database")
    jobs = min(args.jobs or os.cpu_count() or 1, len(selected))
    print(f"Auditing {len(selected)} compilation commands with {jobs} workers")
    failures = 0
    with ThreadPoolExecutor(max_workers=jobs) as workers:
        pending = {workers.submit(run_entry, entry, build, source_root, compiler): entry for entry in selected}
        for index, future in enumerate(as_completed(pending), start=1):
            source = pending[future]["file"]
            try:
                result = future.result()
            except (OSError, ValueError, KeyError, StopIteration) as error:
                print(f"[{index}/{len(selected)}] {source}: {error}")
                failures += 1
                continue
            print(f"[{index}/{len(selected)}] {source} (exit {result.returncode})", flush=True)
            sys.stdout.buffer.write(result.stdout)
            sys.stdout.buffer.flush()
            failures += int(result.returncode != 0)
    print(f"Completed {len(selected)} compilation commands, {failures} failed")
    return int(failures != 0)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError) as error:
        sys.exit(f"policy audit: {error}")
