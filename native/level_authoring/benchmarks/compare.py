import csv
import io
from pathlib import Path
from statistics import median
import subprocess
import sys
import time


def compare(executable: str, scripts: str, output: Path) -> None:
    deadline = time.monotonic() + 180
    rows = []
    for sample in range(6):
        order = ("grid", "direct") if sample % 2 == 0 else ("direct", "grid")
        for variant in order:
            run = subprocess.run(
                [executable, scripts, variant],
                stdout=subprocess.PIPE,
                text=True,
                check=True,
                timeout=max(0, deadline - time.monotonic()),
            )
            (row,) = csv.DictReader(io.StringIO(run.stdout))
            if sample:
                rows.append(dict(sample=sample, variant=variant, **row))

    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)

    print("Five fresh processes per variant after warm-up. Medians:")
    print(f"{'metric':<14} {'grid':>12} {'direct':>12}")
    for metric in rows[0]:
        if metric.endswith(("_ms", "_mib")):
            grid, direct = (
                median(float(row[metric]) for row in rows if row["variant"] == variant)
                for variant in ("grid", "direct")
            )
            print(f"{metric:<14} {grid:12.3f} {direct:12.3f}")
    print(output)


if __name__ == "__main__":
    compare(sys.argv[1], sys.argv[2], Path(sys.argv[3]))
