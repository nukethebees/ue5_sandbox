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

    def invoke(self, action, *sources, owner="test", output=".", other=None, error=None, status=0):
        options = ["--other-root", other] if other else []
        result = subprocess.run(
            [EXECUTABLE, action, owner, output, *options, "--", *sources],
            cwd=self.root, capture_output=True, text=True,
        )
        self.assertEqual(result.returncode, 2 if error else status, result.stderr)
        if error:
            self.assertIn(error, result.stderr)
        return result.stdout

    def test_argument_and_missing_module_failures(self):
        self.invoke("--invalid", "entry", error="Unknown action")
        self.invoke("--check", error="usage:")
        self.invoke("--compile", "entry.lispb", error="Cannot load module entry")

    def test_exact_stems_and_independent_outputs(self):
        self.write("packed-flags.lispb", "(define size 4)")
        self.write("independent.lispb", '(record Other) (export-cpp (header "Other.h" Other))')
        self.write("user.lispb", "(import packed-flags size)")
        sources = ["user.lispb", "packed-flags.lispb", "independent.lispb"]
        self.invoke("--compile", *sources)
        self.assertIn("struct Other", (self.root / "Other.h").read_text())

        self.write("user.lispb", "(import packed_flags size)")
        self.invoke("--check", *sources, error="Unknown Lispb module: packed_flags")

    def test_duplicate_stems(self):
        (self.root / "subdir").mkdir()
        self.write("a.lispb", "")
        self.write("subdir/a.lispb", "")
        for path in ["./a.lispb", "subdir/a.lispb"]:
            self.invoke("--compile", "a.lispb", path, error="duplicate module 'a'")

    def test_check_reports_stale_output_without_rewriting_it(self):
        self.write("values", '(record Value) (export-cpp (header "Value.h" Value))')
        self.invoke("--compile", "values")
        header = self.root / "Value.h"
        modified = header.read_bytes() + b"// modified\n"
        header.write_bytes(modified)

        self.assertEqual(self.invoke("--check", "values", status=1), "Stale Value.h\n")
        self.assertEqual(header.read_bytes(), modified)

    def test_selective_imports_and_lexical_macro_scope(self):
        self.write("records", """
            (record Player)
            (integer-scalar Byte :bit-width 8)
            (define max-players (increment base))
            (defmacro increment (x) `(+ ,x 1))
            (define base 3)
            (define template '(record Example))
            (defmacro publish () template)
            (defmacro helper () '(record Private))
            (defmacro records (caller) `(splice (helper) ,caller))
            (export-cpp (map Byte "std::uint8_t" :header "cstdint")
                        (header "Player.h" (namespace player Player)))
        """)
        self.write("foo", "(import records max-players template)")
        self.invoke("--compile", "foo", "records")
        self.assertTrue((self.root / "Player.h").is_file())
        self.assertFalse((self.root / "Example.h").exists())
        self.write("foo", """
            (import records publish records max-players Byte)
            (define template 12)
            (defmacro helper () '(record Caller))
            (records (helper))
            (publish)
            (defmacro number () `(record Counts (member data Byte :count ,max-players)))
            (number)
            (record Player)
            (export-cpp (header "Example.h" Example)
                        (header "Mix.h" Private Caller)
                        (header "Counts.h" (namespace game Counts Player)))
        """)
        self.invoke("--compile", "foo", "records")
        self.assertTrue((self.root / "Example.h").is_file())
        self.assertIn("Private", (self.root / "Mix.h").read_text())
        self.assertIn("Caller", (self.root / "Mix.h").read_text())
        counts = (self.root / "Counts.h").read_text()
        self.assertIn("std::uint8_t", counts)
        self.assertIn("4", counts)
        self.write("foo", "(import records missing)")
        self.invoke("--compile", "foo", "records", error="module 'records' does not define 'missing'")

    def test_mutual_imports_with_macro_generated_declarations(self):
        self.write("user", """
            (import model Value)
            (defmacro declare () '(splice (record Extra) (record Value)))
            (export-cpp (header "Value.h" Value))
        """)
        self.write("model", "(import user declare) (declare)")
        self.invoke("--compile", "user", "model")
        self.assertIn("struct Value", (self.root / "Value.h").read_text())
        self.invoke("--check", "model", "user")

    def test_rejects_unused_transitive_import(self):
        self.write("provider", "(record Value)")
        self.write("middle", "(import provider Value)")
        self.write("entry", "(import middle Value)")
        self.invoke("--compile", "entry", "middle", "provider",
                    error="module 'middle' does not define 'Value'")

    def test_repeated_and_conflicting_imports(self):
        self.write("left", "(record Value)")
        self.write("right", "(record Value)")
        self.write("entry", "(import left Value) (import left Value)")
        self.invoke("--compile", "entry", "left", "right")

        for conflict in ["(import right Value)", "(record Value)",
                         "(defmacro declare () '(record Value)) (declare)"]:
            with self.subTest(conflict=conflict):
                self.write("entry", f"(import left Value) {conflict}")
                self.invoke("--compile", "entry", "left", "right", error="duplicate binding 'Value'")

    def test_direct_imports_and_exclusive_output_ownership(self):
        sources = ["entry", "left", "shared"]
        self.write("shared", '(record Value) (export-cpp (header "Shared.h" Value))')
        for name in ["entry", "left"]:
            self.write(name, "(import shared Value)")
        self.invoke("--compile", *sources)
        self.invoke("--check", "left", "shared", owner="left", error="claimed")
        self.invoke("--compile", "left", "shared", owner="left", error="claimed")
        self.invoke("--check", *sources)

        self.write("entry", '(record Own) (export-cpp (header "Own.h" Own))')
        self.invoke("--compile", "entry")
        self.assertFalse((self.root / "Shared.h").exists())
        self.invoke("--compile", "left", "shared", owner="left")
        self.invoke("--check", "entry")

        self.write("entry", '(record Other) (export-cpp (header "Shared.h" Other))')
        self.invoke("--compile", "entry", error="claimed")
        self.assertIn("struct Value", (self.root / "Shared.h").read_text())
        self.assertTrue((self.root / "Own.h").is_file())
        self.write("left", "")
        self.invoke("--compile", "left", owner="left")
        self.assertFalse((self.root / "Shared.h").exists())

    def test_evaluated_bounds_and_widths_match_literal_layout(self):
        def compile_values(low, high, width):
            self.write("values", f"""
                (define low -2)
                (define high 3)
                (integer-scalar Q :signed true :bit-width 8 :minimum {low} :maximum {high})
                (integer-scalar Index :signed false :bit-width {width})
                (packed-record Flags (member index Index))
                (export-cpp (header "Values.h" Q Index Flags))
            """)
            self.invoke("--compile", "values")
            return (self.root / "Values.h").read_bytes()

        literal = compile_values("-2", "3", "4")
        self.assertEqual(compile_values("low", "high", "4"), literal)
        self.assertEqual(compile_values("-2", "3", "(+ 2 2)"), literal)

    def test_computed_widths_enforce_range(self):
        for form, purpose in [
            ("(integer-scalar I :signed false :bit-width (+ 64 1))", "integer scalar bit width"),
            ("(packed-record R :bits (- 1 1))", "record bits"),
        ]:
            with self.subTest(purpose=purpose):
                self.write("values", form)
                self.invoke("--compile", "values", error=f"{purpose} must be in the range 1..64")

    def test_overlapping_output_roots(self):
        outer = '(record A) (export-cpp (header "subdir/Value.h" A))'
        self.write("a", outer)
        self.write("b", '(record B) (export-cpp (header "Value.h" B))')
        self.invoke("--compile", "a", other="subdir")
        self.invoke("--compile", "b", owner="inner", output="subdir", other=".", error="claimed")
        self.assertIn("struct A", (self.root / "subdir/Value.h").read_text())

        self.write("a", "")
        self.invoke("--compile", "a", other="subdir")
        self.invoke("--compile", "b", owner="inner", output="subdir", other=".")
        self.write("a", outer)
        self.invoke("--compile", "a", other="subdir", error="claimed")
        self.assertIn("struct B", (self.root / "subdir/Value.h").read_text())

    def test_bad_imports_and_definitions(self):
        self.write("entry", "")
        self.write("a", "(import b y) (define x y)")
        self.write("b", "(import a x) (define y x)")
        self.invoke("--compile", "entry", "a", "b", error="cyclic definition")
        self.invoke("--compile", "a", error="Unknown Lispb module: b")
        self.write("a", "(define x y) (define y x)")
        self.invoke("--compile", "a", error="cyclic definition")
        self.write("a", '(record A) (record B) (export-cpp (header "A.h" A) (header "A.h" B))')
        self.invoke("--compile", "a", error="uplicate")
        self.assertFalse((self.root / "A.h").exists())


if __name__ == "__main__":
    unittest.main()
