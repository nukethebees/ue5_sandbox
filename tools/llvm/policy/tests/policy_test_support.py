from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import re
import subprocess
import tempfile
import unittest


VIEWS = """
namespace std {
template<class T> struct span { span(); span(T*, int); };
}
namespace ioj {
template<class T> struct Vector3SoAView { Vector3SoAView(); Vector3SoAView(T*, T*, T*, int); };
namespace soa_storage_detail { template<bool Const, auto Require> struct CompactViewState {}; }
}
namespace ioj::sim {
struct Compact : ioj::soa_storage_detail::CompactViewState<false, 0> { Compact(); };
struct LineTracesConstView { std::span<int> starts; std::span<int> ends; };
struct ValueSnapshot { int snapshot; };
}
using View = ioj::Vector3SoAView<float>;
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


class PolicyTest(unittest.TestCase):
    compiler: str
    check: str
    subsystem = "player"

    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory(prefix="ioj policy ")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.native = self.root / "native"
        self.player = self.native / "player"
        self.source = self.native / self.subsystem / "input.cpp"
        self.source.parent.mkdir(parents=True)

    def run_compiler(self, source: Path, *args: str, policy: bool = True, with_root: bool = True,
                     policy_warnings: bool = True,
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
            flags.extend(["-Wioj-policy", "-Werror=ioj-architecture", "-Wno-error=ioj-simulation",
                          "-Werror=ioj-naming"])
        if policy:
            flags.extend(["-Xclang", "-add-plugin", "-Xclang", "ioj-policy"])
            if with_root:
                flags.extend(["-Xclang", "-plugin-arg-ioj-policy", "-Xclang", f"native-root={self.native}"])

        return subprocess.run([self.compiler, *flags, *args, str(source)], cwd=self.root,
                              capture_output=True, text=True, encoding="utf-8", errors="replace")

    def compile(self, source: Path, *args, **options) -> tuple[str, list[Finding]]:
        result = self.run_compiler(source, *args, **options)
        output = result.stdout + result.stderr
        pattern = (r"^(.+?):(\d+):(\d+): (error|warning): [^\n]*"
                   r"\[(?:-Werror,)?-W(ioj-[a-z-]+)\]$")
        findings = [Finding(Path(path), int(line), int(column), severity, rule)
                    for path, line, column, severity, rule in re.findall(pattern, output, re.MULTILINE)]
        errors = [f for f in findings if f.severity == "error"]
        self.assertEqual(output.count(": error: "), len(errors), output)
        self.assertEqual(result.returncode, int(bool(errors)), output)
        self.assertEqual(len(set(findings)), len(findings), output)
        return output, findings

    def assert_project_severities(self, findings: list[Finding], output: str) -> None:
        for finding in findings:
            severity = "warning" if finding.rule.startswith("ioj-loop-") else "error"
            self.assertEqual(finding.severity, severity, output)

    def audit(self, code: str, expected: list[tuple[str, int, str]], extra_args=()) -> None:
        self.source.write_text(code, encoding="utf-8")
        output, findings = self.compile(self.source, *extra_args)
        self.assert_project_severities(findings, output)
        self.assertCountEqual([(f.file.name, f.line, f.rule) for f in findings], expected, output)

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
            if finding.rule == self.check:
                self.assertEqual(finding.file, self.source, output)
                self.assertIn(finding.line, locations, output)
                actual[locations[finding.line]].append(finding)
        for name, count in counts.items():
            with self.subTest(case=name):
                self.assertEqual(len(actual[name]), count, f"{self.check}: {name}: {actual[name]}")
