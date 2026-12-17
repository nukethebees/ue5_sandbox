import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


EXECUTABLE = Path(sys.argv.pop(1)).resolve()


class ModuleTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.write(".clang-format", "BasedOnStyle: LLVM\n")

    def write(self, name, contents):
        (self.root / name).write_text(contents, encoding="utf-8")

    def project(self, modules):
        self.write("project.lispb", f'(lispb-project :language-version 2 :project-root "." {modules})')

    def invoke(self, action, entry, *args, error=None, status=0):
        result = subprocess.run(
            [EXECUTABLE, "project.lispb", action, entry, *args],
            cwd=self.root, capture_output=True, text=True,
        )
        self.assertEqual(result.returncode, 2 if error else status, result.stderr)
        if error:
            self.assertIn(error, result.stderr)
        return result.stdout

    def test_argument_and_missing_module_failures(self):
        self.invoke("--invalid", "entry", error="Unknown action")
        self.project('(module entry "missing")')
        self.invoke("--check", "other", error="Unknown Lispb module")
        self.invoke("--compile", "entry", error="Cannot load module entry")

    def test_check_reports_stale_output_without_rewriting_it(self):
        self.project('(module values "values")')
        self.write("values", '(schema values :header "Value.h" (record Value (projections (cpp))))')
        self.invoke("--compile", "values")
        header = self.root / "Value.h"
        modified = header.read_bytes() + b"// modified\n"
        header.write_bytes(modified)

        self.assertEqual(self.invoke("--check", "values", status=1), "Stale Value.h\n")
        self.assertEqual(header.read_bytes(), modified)

    def test_selective_imports_and_lexical_macro_scope(self):
        self.project('(module foo "foo" :imports (records)) (module records "records")')
        self.write("records", """
            (schema player :header "Player.h" (record Player (projections (cpp))))
            (define max-players (increment base))
            (defmacro increment (x) `(+ ,x 1))
            (define base 3)
            (define template '(schema example :header "Example.h" (record Example (projections (cpp)))))
            (defmacro publish () template)
            (defmacro helper () '(record Private (projections (cpp))))
            (defmacro records (caller) `(schema mix :header "Mix.h" (helper) ,caller))
            (export player max-players template publish records)
        """)
        self.write("foo", "(import records player max-players template)")
        self.invoke("--compile", "foo")
        self.assertTrue((self.root / "Player.h").is_file())
        self.assertFalse((self.root / "Example.h").exists())
        self.write("foo", """
            (import records publish records max-players)
            (define template 12)
            (defmacro helper () '(record Caller (projections (cpp))))
            (records (helper))
            (publish)
            (defmacro number () `(schema counts :header "Counts.h"
                (record Counts (member data int :count ,max-players) (projections (cpp)))))
            (number)
        """)
        self.invoke("--compile", "foo")
        self.assertTrue((self.root / "Example.h").is_file())
        self.assertIn("Private", (self.root / "Mix.h").read_text())
        self.assertIn("Caller", (self.root / "Mix.h").read_text())
        self.assertTrue((self.root / "Example.h").is_file())
        self.assertIn("4", (self.root / "Counts.h").read_text())
        self.write("foo", "(import records base)")
        self.invoke("--compile", "foo", error="does not export")

    def test_diamond_imports_and_exclusive_output_ownership(self):
        self.project("""
            (module shared "shared")
            (module left "left" :imports (shared))
            (module right "right" :imports (shared))
            (module diamond "diamond" :imports (left right))
        """)
        self.write("shared", '(schema value :header "Shared.h" (record Value (projections (cpp)))) (export value)')
        for name in ["left", "right"]:
            self.write(name, "(import shared value) (export value)")
        self.write("diamond", "(import left value) (import right value)")
        self.invoke("--compile", "diamond")
        self.invoke("--check", "left", error="claimed")
        self.invoke("--compile", "left", error="claimed")
        self.invoke("--check", "diamond")

        self.write("diamond", '(schema own :header "Own.h" (record Own (projections (cpp))))')
        self.invoke("--compile", "diamond")
        self.assertFalse((self.root / "Shared.h").exists())
        self.invoke("--compile", "left")
        self.invoke("--check", "diamond")

        self.write("diamond", '(schema other :header "Shared.h" (record Other (projections (cpp))))')
        self.invoke("--compile", "diamond", error="claimed")
        self.assertIn("struct Value", (self.root / "Shared.h").read_text())
        self.assertTrue((self.root / "Own.h").is_file())
        self.write("left", "")
        self.invoke("--compile", "left")
        self.assertFalse((self.root / "Shared.h").exists())

    def test_evaluated_bounds_and_widths_match_literal_layout(self):
        self.project('(module values "values")')

        def compile_values(low, high, width):
            self.write("values", f"""
                (define low -2)
                (define high 3)
                (schema values :header "Values.h"
                  (integer-scalar Q :signed true :bit-width 8 :minimum {low} :maximum {high}
                    (projections (cpp)))
                  (integer-scalar Index :signed false :bit-width {width} (projections (cpp)))
                  (packed-record Flags
                    (member index @Index)
                    (projections (cpp))))
            """)
            self.invoke("--compile", "values")
            return (self.root / "Values.h").read_bytes()

        literal = compile_values("-2", "3", "4")
        self.assertEqual(compile_values("low", "high", "4"), literal)
        self.assertEqual(compile_values("-2", "3", "(+ 2 2)"), literal)

    def test_computed_widths_enforce_range(self):
        self.project('(module values "values")')
        for form, purpose in [
            ("(integer-scalar I :signed false :bit-width (+ 64 1))", "integer scalar bit width"),
            ("(packed-record R :bits (- 1 1))", "record bits"),
        ]:
            with self.subTest(purpose=purpose):
                self.write("values", f'(schema s :header "S.h" {form})')
                self.invoke("--compile", "values", error=f"{purpose} must be in the range 1..64")

    def test_overlapping_output_roots(self):
        self.project('(module a "a") (module b "b" :output-root (project-path "subdir"))')
        self.write("a", '(schema a :header "subdir/Value.h" (record A (projections (cpp))))')
        self.write("b", '(schema b :header "Value.h" (record B (projections (cpp))))')
        self.invoke("--compile", "a")
        self.invoke("--compile", "b", error="claimed")
        self.assertIn("struct A", (self.root / "subdir/Value.h").read_text())

    def test_bad_graphs_and_definitions(self):
        self.project('(module a "a" :imports (b)) (module b "b" :imports (a))')
        self.invoke("--compile", "a", error="a -> b -> a")
        self.project('(module a "a" :imports (b))')
        self.invoke("--compile", "a", error="unknown module dependency")
        self.project('(module a "a") (module b "./a")')
        self.invoke("--compile", "a", error="duplicate module file")
        self.project('(module a "a") (module b "b")')
        self.write("a", "(import b x)")
        self.invoke("--compile", "a", error="direct manifest dependency")
        self.write("a", "(define x y) (define y x)")
        self.invoke("--compile", "a", error="cyclic definition")
        self.write("a", '(schema a :header "A.h") (schema b :header "A.h")')
        self.invoke("--compile", "a", error="uplicate")
        self.assertFalse((self.root / "A.h").exists())


if __name__ == "__main__":
    unittest.main()
