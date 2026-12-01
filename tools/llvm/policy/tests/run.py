"""Run the frontend policy regressions through the candidate compiler."""
import argparse
from pathlib import Path
import unittest

from policy_test_support import PolicyTest


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", required=True)
    args = parser.parse_args()
    PolicyTest.compiler = args.compiler
    suite = unittest.defaultTestLoader.discover(Path(__file__).parent)
    raise SystemExit(0 if unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful() else 1)
