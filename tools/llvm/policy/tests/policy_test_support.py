from __future__ import annotations

from dataclasses import dataclass
import json
from pathlib import Path
import re
import subprocess
import tempfile
import unittest


CONFIG = Path(__file__).resolve().parents[1] / "restrictions.json"
Check = str | tuple[str, str]


def restricted_type(name: str) -> tuple[str, str]:
    return "ioj-restricted-types", f"use of type '{name}' requires explicit approval"


def restricted_function(name: str) -> tuple[str, str]:
    return "ioj-restricted-functions", f"use of function '{name}' requires explicit approval"


def restricted_variable(name: str) -> tuple[str, str]:
    return "ioj-restricted-variables", f"use of variable '{name}' requires explicit approval"


def restricted_include(name: str) -> tuple[str, str]:
    return "ioj-restricted-includes", f"including <{name}> requires explicit approval"


VIEWS = """
namespace std {
template<class T> struct span { span(); span(T*, int); };
}
namespace ioj {
struct TickCountdownView { TickCountdownView(); TickCountdownView(int*, int); };
struct PeriodicTickCountdownView { std::span<int> remaining; std::span<int> periods; };
}
namespace ioj::sim {
struct DerivedView : ioj::TickCountdownView { DerivedView(); };
struct ValueSnapshot { int snapshot; };
}
using View = ioj::TickCountdownView;
struct OrdinaryView { OrdinaryView(); };
View resolve();
View const& borrowed();
void consume(View);
struct Items { View positions(); int misleading_view(); int ordinary(); };
"""


@dataclass(frozen=True)
class Finding:
    file: Path
    line: int
    column: int
    severity: str
    rule: str
    message: str

    @property
    def check(self) -> Check:
        if self.rule.startswith("ioj-restricted-"):
            return self.rule, self.message
        return self.rule


class PolicyTest(unittest.TestCase):
    compiler: str
    check: Check
    subsystem = "app"

    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory(prefix="ioj policy ")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.ioj = self.root / "ioj"
        self.app = self.ioj / "app"
        self.source = self.ioj / self.subsystem / "input.cpp"
        self.source.parent.mkdir(parents=True)

    def write_config(self, **sections) -> Path:
        config = self.root / "restrictions.json"
        data = {"types": [], "functions": [], "variables": [], "includes": [], **sections}
        config.write_text(json.dumps(data), encoding="utf-8")
        return config

    def run_compiler(self, source: Path, *args: str, policy: bool = True, with_root: bool = True,
                     policy_warnings: bool = True, config: Path | None = CONFIG,
                     syntax_only: bool = True, driver: str = "g++") -> subprocess.CompletedProcess[str]:
        flags = ["--driver-mode=" + driver]
        if driver == "cl":
            flags.extend(["/nologo", "/std:c++latest", "/EHsc", "/clang:-fdiagnostics-format=clang",
                          "/clang:-ferror-limit=0"])
            if syntax_only:
                flags.append("/Zs")
        else:
            flags.extend(["-std=c++23", "-fdiagnostics-format=clang", "-ferror-limit=0",
                          "-fno-delayed-template-parsing"])
            if syntax_only:
                flags.append("-fsyntax-only")

        if policy_warnings:
            flags.extend(["-Wioj-policy", "-Werror=ioj-architecture", "-Werror=ioj-naming"])
        if policy:
            flags.extend(["-Xclang", "-add-plugin", "-Xclang", "ioj-policy"])
            if config is not None:
                flags.extend(["-Xclang", "-plugin-arg-ioj-policy", "-Xclang", f"config={config}"])
            if with_root:
                flags.extend(["-Xclang", "-plugin-arg-ioj-policy", "-Xclang", f"native-root={self.ioj}"])

        return subprocess.run([self.compiler, *flags, *args, str(source)], cwd=self.root,
                              capture_output=True, text=True, encoding="utf-8", errors="replace")

    def compile(self, source: Path, *args, **options) -> tuple[str, list[Finding]]:
        result = self.run_compiler(source, *args, **options)
        output = result.stdout + result.stderr
        pattern = (r"^(.+?):(\d+):(\d+): (error|warning): ([^\n]*) "
                   r"\[(?:-Werror,)?-W(ioj-[a-z-]+)\]$")
        findings = [Finding(Path(path), int(line), int(column), severity, rule, message)
                    for path, line, column, severity, message, rule in re.findall(pattern, output, re.MULTILINE)]
        errors = [f for f in findings if f.severity == "error"]
        self.assertEqual(output.count(": error: "), len(errors), output)
        self.assertEqual(result.returncode, int(bool(errors)), output)
        self.assertEqual(len(set(findings)), len(findings), output)
        return output, findings

    def assert_project_severities(self, findings: list[Finding], output: str) -> None:
        for finding in findings:
            severity = "warning" if finding.rule.startswith("ioj-loop-") else "error"
            self.assertEqual(finding.severity, severity, output)

    def audit(self, code: str, expected: list[tuple[str, int, Check]], extra_args=(), *, config=CONFIG) -> None:
        self.source.write_text(code, encoding="utf-8")
        output, findings = self.compile(self.source, *extra_args, config=config)
        self.assert_project_severities(findings, output)
        self.assertCountEqual([(f.file.name, f.line, f.check) for f in findings], expected, output)

    def assert_cases(self, declarations: str, cases, *, at_namespace_scope: bool = False,
                     parameters: str = "", args=()) -> None:
        # Share the expensive STL parse. Separate namespaces keep each case's declarations independent.
        lines = declarations.splitlines()
        locations = {}
        counts = {}
        for index, (name, body, count) in enumerate(cases):
            lines.append(f"namespace policy_case_{index} {{")
            if not at_namespace_scope:
                lines.append(f"void test({parameters}) {{")
            first = len(lines) + 1
            lines.extend(body.splitlines())
            for line in range(first, len(lines) + 1):
                locations[line] = name
            if not at_namespace_scope:
                lines.append("}")
            lines.append("}")
            counts[name] = count

        self.source.write_text("\n".join(lines) + "\n", encoding="utf-8")
        output, findings = self.compile(self.source, *args)
        self.assert_project_severities(findings, output)
        actual = {name: [] for name in counts}
        for finding in findings:
            if finding.check == self.check:
                self.assertEqual(finding.file, self.source, output)
                self.assertIn(finding.line, locations, output)
                actual[locations[finding.line]].append(finding)
        for name, count in counts.items():
            with self.subTest(case=name):
                self.assertEqual(len(actual[name]), count, f"{self.check}: {name}: {actual[name]}")
