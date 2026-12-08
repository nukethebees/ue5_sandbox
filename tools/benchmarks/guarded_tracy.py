"""Capture a Windows native or rendered simulation benchmark under commit and wall-clock limits."""

import argparse
from contextlib import ExitStack
import ctypes as ct
from ctypes import wintypes as wt
import json
import math
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import time
import uuid


GIB = 1024**3
MAX_COMMIT = 48 * GIB
HOST_RESERVE = 16 * GIB
ARENA_ALLOWANCE = 20 * GIB
MAX_SECONDS = 180
ROOT = Path(__file__).resolve().parents[2]
SIZE = ct.c_size_t


class BasicLimits(ct.Structure):
    _fields_ = [
        ("process_time", ct.c_int64), ("job_time", ct.c_int64), ("flags", wt.DWORD),
        ("min_working_set", SIZE), ("max_working_set", SIZE), ("active_processes", wt.DWORD),
        ("affinity", SIZE), ("priority", wt.DWORD), ("scheduling", wt.DWORD),
    ]


class ExtendedLimits(ct.Structure):
    _fields_ = [
        ("basic", BasicLimits), ("io_counters", ct.c_uint64 * 6),
        ("process_commit_limit", SIZE), ("job_commit_limit", SIZE),
        ("peak_process_commit", SIZE), ("peak_job_commit", SIZE),
    ]


class Performance(ct.Structure):
    _fields_ = [
        ("cb", wt.DWORD), ("commit_total", SIZE), ("commit_limit", SIZE), ("commit_peak", SIZE),
        ("physical_total", SIZE), ("physical_available", SIZE), ("system_cache", SIZE),
        ("kernel_total", SIZE), ("kernel_paged", SIZE), ("kernel_nonpaged", SIZE),
        ("page_size", SIZE), ("handles", wt.DWORD), ("processes", wt.DWORD), ("threads", wt.DWORD),
    ]


def windows_function(dll, name, result, *args):
    function = getattr(dll, name)
    function.argtypes = args
    function.restype = result

    def checked(*values):
        returned = function(*values)
        if not returned:
            raise ct.WinError(ct.get_last_error())
        return returned

    return checked


if os.name == "nt":
    kernel = ct.WinDLL("kernel32", use_last_error=True)
    create_job = windows_function(kernel, "CreateJobObjectW", wt.HANDLE, wt.LPVOID, wt.LPCWSTR)
    open_job = windows_function(kernel, "OpenJobObjectW", wt.HANDLE, wt.DWORD, wt.BOOL, wt.LPCWSTR)
    assign_job = windows_function(kernel, "AssignProcessToJobObject", wt.BOOL, wt.HANDLE, wt.HANDLE)
    close = windows_function(kernel, "CloseHandle", wt.BOOL, wt.HANDLE)
    set_job = windows_function(kernel, "SetInformationJobObject", wt.BOOL,
                               wt.HANDLE, wt.DWORD, wt.LPVOID, wt.DWORD)
    query_job = windows_function(kernel, "QueryInformationJobObject", wt.BOOL,
                                 wt.HANDLE, wt.DWORD, wt.LPVOID, wt.DWORD, wt.LPVOID)
    performance = windows_function(kernel, "K32GetPerformanceInfo", wt.BOOL,
                                   ct.POINTER(Performance), wt.DWORD)


def available_memory():
    info = Performance()
    performance(ct.byref(info), ct.sizeof(info))
    return (info.physical_available * info.page_size,
            (info.commit_limit - info.commit_total) * info.page_size)


def launch_in_job(job_name, command):
    # The launcher joins before creating the real process. Both workloads and their descendants
    # inherit the non-breakaway job at birth. Only the supervisor retains a handle to the job.
    handle = open_job(0x0001, False, job_name)  # JOB_OBJECT_ASSIGN_PROCESS
    try:
        assign_job(handle, wt.HANDLE(-1))  # current process pseudo-handle
    finally:
        close(handle)
    return subprocess.run(command, stdin=sys.stdin, stdout=sys.stdout, stderr=sys.stderr,
                          creationflags=subprocess.CREATE_NO_WINDOW).returncode


def launch(job_name, command, stdout, stderr, port=None):
    return subprocess.Popen(
        [sys.executable, str(Path(__file__).resolve()), "--in-job", job_name, *command],
        cwd=ROOT, stdin=subprocess.DEVNULL, stdout=stdout, stderr=stderr,
        env={**os.environ, "TRACY_PORT": str(port)} if port is not None else None,
        creationflags=subprocess.CREATE_NO_WINDOW,
    )


def publish_trace_links(trace, level, mode, configuration):
    root = ROOT / ".local/benchmarks"
    variant = "headless" if mode == "headless" else f"{mode}-{configuration}"
    links = (root / "latest.tracy", root / "latest" / f"{level.stem}-{variant}.tracy")
    for link in links:
        link.parent.mkdir(parents=True, exist_ok=True)
        if link.exists() and not link.is_symlink() and link.stat().st_nlink == 1:
            raise FileExistsError(f"Keeping existing file at {link}")
        temporary = link.with_suffix(f".{uuid.uuid4().hex}.tmp")
        try:
            # Tracy on Windows uses _stat64, which reports zero bytes for file symlinks.
            temporary.hardlink_to(trace)
            temporary.replace(link)
        finally:
            temporary.unlink(missing_ok=True)
        print(f"Latest capture: {link}")


def capture(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    print(f"Capture artifacts: {out}", flush=True)
    start = time.monotonic()
    stop_file = out / "stop.request"
    rendered = args.display_mode != "headless"
    trace = out / "battle.tracy"
    insights_trace = out / "battle.utrace"
    report = {
        "reason": "starting", "job_commit_ceiling_bytes": MAX_COMMIT,
        "host_reserve_bytes": HOST_RESERVE, "arena_allowance_bytes": ARENA_ALLOWANCE,
        "wall_limit_seconds": args.wall_seconds, "peak_job_commit_bytes": 0,
    }

    def save(*, final=False):
        report["elapsed_wall_seconds"] = round(time.monotonic() - start, 3)
        temp = out / "guard.tmp"
        target = out / "guard.json"
        temp.write_text(json.dumps(report, indent=2), encoding="utf-8")
        try:
            return temp.replace(target)
        except PermissionError as error:
            # A Windows reader can briefly deny rename. Keep supervising the job.
            if error.winerror not in (5, 32) or not target.is_file():
                raise
            if final:
                return temp.replace(out / "guard-final.json")

    job = None
    bench = None
    tracy = None
    try:
        physical, commit = available_memory()
        limit = min(MAX_COMMIT, physical - HOST_RESERVE, commit - HOST_RESERVE)
        report.update(initial_available_physical_bytes=physical, initial_available_commit_bytes=commit,
                      minimum_available_physical_bytes=physical, minimum_available_commit_bytes=commit,
                      job_commit_limit_bytes=max(0, limit))
        if limit < ARENA_ALLOWANCE:
            raise RuntimeError("Preflight failed: insufficient headroom for the 20 GiB arena")
        level = args.level.resolve(strict=True)
        capture_exe = shutil.which(args.capture)
        if not capture_exe:
            raise FileNotFoundError(f"Tracy capture executable was not found: {args.capture}")
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]

        name = f"Local\\IOJ-guarded-tracy-{uuid.uuid4()}"
        job = create_job(None, name)
        limits = ExtendedLimits()
        limits.basic.flags = 0x2000 | 0x0200  # KILL_ON_JOB_CLOSE | JOB_MEMORY
        limits.job_commit_limit = limit
        set_job(job, 9, ct.byref(limits), ct.sizeof(limits))  # JobObjectExtendedLimitInformation
        with ExitStack() as files:
            if rendered:
                stage = ROOT / "out/game-package/Win64" / args.configuration / "stage"
                benchmark = (stage / "Windows/Sandbox/Binaries/Win64/ioj.exe").resolve(strict=True)
                command = [str(benchmark), "--level", str(level), "--seconds", str(args.seconds),
                           "--display-mode", args.display_mode, "--view-from", "-800000", "0", "150000",
                           "-10", "0", "0", "--wait-for-profiler", str(args.wall_seconds)]
                if args.display_mode == "windowed":
                    command.extend(["--window-size", "1920x1080", "--no-remember-window-position"])
                if args.insights:
                    command.extend(["--startup-trace", str(insights_trace)])
                log_path = out / "player.log"
                stdout = files.enter_context(log_path.open("xb"))
                stderr = subprocess.STDOUT
            else:
                benchmark = args.benchmark.resolve(strict=True)
                command = [str(benchmark), "--level", str(level), "--seconds", str(args.seconds),
                           "--wait-for-profiler", str(args.wall_seconds),
                           "--stop-file", str(stop_file)]
                log_path = out / "progress.log"
                stdout = files.enter_context((out / "result.json").open("xb"))
                stderr = files.enter_context(log_path.open("xb"))
            capture_log = files.enter_context((out / "capture.log").open("xb"))
            report.update(reason="running", benchmark=command, tracy_port=port)
            save()
            bench = launch(name, command, stdout, stderr, port)
            reader = files.enter_context(log_path.open("rb"))
            deadline = start + args.wall_seconds
            flush_at = deadline - min(15, args.wall_seconds / 4)
            first_progress = None
            stop_reason = None
            pending = b""
            last_save = start
            while True:
                now = time.monotonic()
                physical, commit = available_memory()
                query_job(job, 9, ct.byref(limits), ct.sizeof(limits), None)
                report["peak_job_commit_bytes"] = limits.peak_job_commit
                report["minimum_available_physical_bytes"] = min(
                    physical, report["minimum_available_physical_bytes"])
                report["minimum_available_commit_bytes"] = min(
                    commit, report["minimum_available_commit_bytes"])
                if min(physical, commit) <= HOST_RESERVE:
                    report["reason"] = "host headroom limit"
                    break
                if now >= deadline:
                    report["reason"] = "wall-clock limit"
                    break

                lines = (pending + reader.read(65536)).split(b"\n")
                pending = lines.pop()
                for line in lines:
                    if b"profiler-ready" in line and tracy is None:
                        tracy = launch(name, [capture_exe, "-a", "127.0.0.1", "-p", str(port),
                                              "-o", str(trace)], capture_log, subprocess.STDOUT, port)
                    if b"progress" in line:
                        report["last_progress"] = line.decode(errors="replace").strip()
                        if first_progress is None:
                            first_progress = now

                bench_code = bench.poll()
                tracy_code = tracy.poll() if tracy else None
                if bench_code is not None and (not tracy or tracy_code is not None):
                    if bench_code != 0:
                        report["reason"] = f"benchmark exited with code {bench_code}"
                    elif rendered and b"Rendered benchmark complete" not in log_path.read_bytes():
                        report["reason"] = "player exited before benchmark completion"
                    elif not tracy or tracy_code != 0 or not trace.is_file() or trace.stat().st_size == 0:
                        report["reason"] = "capture failed or no trace saved"
                    elif args.insights and (not insights_trace.is_file() or insights_trace.stat().st_size == 0):
                        report["reason"] = "no Unreal Insights trace saved"
                    else:
                        report["reason"] = stop_reason or "completed"
                    break

                if not stop_reason:
                    if tracy_code not in (None, 0) and bench_code is None:
                        stop_reason = "capture exited"
                    elif not rendered and now >= flush_at:
                        stop_reason = "wall-clock budget approaching"
                    elif min(physical, commit) < HOST_RESERVE + GIB or limits.peak_job_commit >= limit - GIB:
                        stop_reason = "memory budget approaching"
                    elif first_progress is not None and args.stop_after_seconds is not None and (
                            now - first_progress >= args.stop_after_seconds):
                        stop_reason = "fixture stop requested"
                    elif stop_file.exists():
                        stop_reason = "external stop requested"
                    if stop_reason:
                        if rendered:
                            report["reason"] = stop_reason
                            break
                        stop_file.touch()
                        report["stop_requested"] = stop_reason
                        save()
                if now - last_save >= 1:
                    save()
                    last_save = now
                time.sleep(min(0.1, max(0, deadline - time.monotonic())))
    except (OSError, RuntimeError, KeyboardInterrupt) as error:
        report["reason"] = str(error) or "interrupted"
    finally:
        if job:
            close(job)  # forcibly ends every surviving workload process
        report["benchmark_exit_code"] = bench.poll() if bench else None
        report["capture_exit_code"] = tracy.poll() if tracy else None
        report["trace_bytes"] = trace.stat().st_size if trace.is_file() else 0
        if args.insights:
            report["insights_trace_bytes"] = insights_trace.stat().st_size if insights_trace.is_file() else 0
        final_report = save(final=True)
    print(f"{report['reason']}. See {final_report}", flush=True)
    if report["reason"] == "completed":
        try:
            publish_trace_links(trace, level, args.display_mode, args.configuration)
        except OSError as error:
            print(f"Saved {trace}, but could not update latest capture links: {error}", file=sys.stderr)
    successful = ("completed",) if rendered else ("completed", "fixture stop requested", "external stop requested")
    return 0 if report["reason"] in successful else 1


def main():
    if os.name != "nt":
        raise SystemExit("This supervisor requires Windows job objects.")
    if sys.argv[1:2] == ["--in-job"]:
        return launch_in_job(sys.argv[2], sys.argv[3:])
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--level", required=True, type=Path)
    parser.add_argument("--seconds", required=True, type=float, help="Requested simulated duration")
    parser.add_argument("--output", required=True, type=Path, help="A new artifact directory")
    parser.add_argument("--benchmark", type=Path,
                        default=ROOT / "out/build/native-benchmark/bin/native-simulation-benchmark.exe")
    parser.add_argument("--display-mode", choices=("headless", "windowed", "borderless"), default="headless",
                        help="Capture Tracy from the native simulation or a staged observer player")
    parser.add_argument("--configuration", choices=("Development", "ShippingBenchmark"), default="Development",
                        help="Staged player configuration for rendered runs (default: Development)")
    parser.add_argument("--insights", action="store_true",
                        help="Also save an Unreal Insights trace for a rendered Development run")
    parser.add_argument("--capture", default="tracy-capture")
    parser.add_argument("--wall-seconds", type=int, default=MAX_SECONDS)
    parser.add_argument("--stop-after-seconds", type=float,
                        help="Request a cooperative fixture stop this long after first progress")
    args = parser.parse_args()
    if not math.isfinite(args.seconds) or args.seconds <= 0 or not 1 <= args.wall_seconds <= MAX_SECONDS:
        parser.error("Use positive simulated seconds and a wall-clock budget of 1 to 180 seconds")
    if args.stop_after_seconds is not None and not 0 <= args.stop_after_seconds < args.wall_seconds:
        parser.error("Fixture stop time must be nonnegative and below the wall-clock budget")
    if args.display_mode != "headless" and args.stop_after_seconds is not None:
        parser.error("--stop-after-seconds is only supported by the native Tracy fixture")
    if args.display_mode == "headless" and args.configuration != "Development":
        parser.error("--configuration selects a rendered player; use --display-mode windowed or borderless")
    if args.insights and (args.display_mode == "headless" or args.configuration != "Development"):
        parser.error("--insights needs a rendered Development player")
    return capture(args)


if __name__ == "__main__":
    sys.exit(main())
