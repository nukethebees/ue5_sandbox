import json
from pathlib import Path
import sys


def check_database(database: Path) -> None:
    native = Path(__file__).resolve().parents[3] / "native"
    entries = {Path(row["file"]).resolve() for row in json.loads(database.read_text())}
    expected = set((native / "player").rglob("*.cpp"))
    expected.update((native / "player/main.cpp", native / "lispb/src/main.cpp"))
    missing = sorted(expected - entries)
    if missing:
        raise ValueError(f"Missing native audit sources: {missing}")


if __name__ == "__main__":
    check_database(Path(sys.argv[1]))
