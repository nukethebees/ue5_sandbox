import json
from pathlib import Path
import sys


def check_database(database: Path) -> None:
    ioj = Path(__file__).resolve().parents[3] / "ioj"
    entries = {Path(row["file"]).resolve() for row in json.loads(database.read_text())}
    expected = set((ioj / "app").rglob("*.cpp"))
    expected.update((ioj / "app/main.cpp", ioj / "lispb/src/main.cpp"))
    missing = sorted(expected - entries)
    if missing:
        raise ValueError(f"Missing ioj audit sources: {missing}")


if __name__ == "__main__":
    check_database(Path(sys.argv[1]))
