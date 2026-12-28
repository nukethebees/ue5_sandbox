import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


EXECUTABLE = Path(sys.argv.pop(1)).resolve()
COMMON_SCALARS = Path(__file__).resolve().parents[3] / "lispb/schema/common-scalars.lispb"


class ModuleTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.write(".clang-format", "BasedOnStyle: LLVM\n")

    def write(self, name, contents):
        (self.root / name).write_text(contents, encoding="utf-8")

    def invoke(self, action, *sources, error=None, status=0):
        result = subprocess.run(
            [EXECUTABLE, action, ".", "--", *sources],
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
        self.write("packed-flags.lispb", "(define size 4u32)")
        self.write("independent.lispb", '(record other) (export-cpp (header "Other.h" other))')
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
        self.write("values", '(record value) (export-cpp (header "Value.h" value))')
        self.invoke("--compile", "values")
        header = self.root / "Value.h"
        modified = header.read_bytes() + b"// modified\n"
        header.write_bytes(modified)

        self.assertEqual(self.invoke("--check", "values", status=1), "Stale Value.h\n")
        self.assertEqual(header.read_bytes(), modified)

    def test_property_spellings_as_one_macro_argument(self):
        source = """
            (defmacro declare (property)
              `(tagged-union flag (tag flag-kind) (case off ,property) (case on)))
            (declare :value 2u32)
            (export-cpp (header "Flag.h" flag))
        """
        self.write("flags", source)
        self.invoke("--compile", "flags")
        self.assertIn("Off = 2", (self.root / "Flag.h").read_text())

        self.write("flags", source.replace(":value 2u32", "((quote value) 2u32)"))
        self.invoke("--check", "flags")

    def test_macro_diagnostic_preserves_literal_spelling(self):
        self.write("entry", """
            (defmacro invalid () `(record item (member x ,0x2Au32)))
            (invalid)
        """)
        self.invoke("--compile", "entry", error="expected type, got 0x2Au32")

    def test_selective_imports_and_lexical_macro_scope(self):
        self.write("records", """
            (record player)
            (define max-players (+ base 1u8))
            (define base 3u8)
            (defmacro increment (value) `(splice (+ ,value 1u8)))
            (defmacro publish () '(record example))
            (defmacro helper () '(record private))
            (defmacro records (caller) `(splice (helper) ,caller))
            (export-cpp (header "Player.h" (namespace "player" player)))
        """)
        self.write("foo", "(import records max-players)")
        self.invoke("--compile", "foo", "records")
        self.assertTrue((self.root / "Player.h").is_file())
        self.assertFalse((self.root / "Example.h").exists())
        self.write("foo", """
            (import records publish records increment max-players)
            (define capacity (increment max-players))
            (defmacro helper () '(record caller))
            (records (helper))
            (publish)
            (defmacro number (value) `(record counts (member data u8 :default ,value)))
            (number capacity)
            (record player)
            (export-cpp (header "Example.h" example)
                        (header "Mix.h" private caller)
                        (header "Counts.h" (namespace "game" counts player)))
        """)
        self.invoke("--compile", "foo", "records", COMMON_SCALARS)
        self.assertTrue((self.root / "Example.h").is_file())
        self.assertIn("Private", (self.root / "Mix.h").read_text())
        self.assertIn("Caller", (self.root / "Mix.h").read_text())
        counts = (self.root / "Counts.h").read_text()
        self.assertIn("std::uint8_t data{5};", counts)
        self.write("foo", "(import records missing)")
        self.invoke("--compile", "foo", "records", error="module 'records' does not define 'missing'")

    def test_module_macro_and_import_ranges(self):
        self.write("empty", "")
        for provider, consumer, record in [("left", "first", "alpha"), ("right", "second", "beta")]:
            self.write(provider, f"""
                (defmacro declare () '(helper))
                (defmacro helper () '(record {record}))
            """)
            self.write(consumer, f"""
                (import {provider} declare)
                (publish)
                (defmacro publish () '(declare))
                (export-cpp (header "{consumer}.h" {record}))
            """)

        sources = ["first", "left", "empty", "second", "right"]
        self.invoke("--compile", *sources)
        self.assertIn("struct Alpha", (self.root / "first.h").read_text())
        self.assertIn("struct Beta", (self.root / "second.h").read_text())
        self.invoke("--check", *reversed(sources))

    def test_macro_binding_collisions(self):
        macro = "(defmacro value () '(record item))"
        self.write("macros", macro)
        self.write("types", "(record value)")
        for bindings in [
            f"{macro} {macro}",
            f"{macro} (define value 1u32)",
            f"{macro} (record value)",
            "(import macros value) (define value 1u32) (value)",
            "(import macros value) (import types value)",
            "(import types value) (import macros value)",
        ]:
            with self.subTest(bindings=bindings):
                self.write("entry", bindings)
                self.invoke("--compile", "entry", "macros", "types", error="duplicate binding 'value'")

    def test_malformed_definitions(self):
        for source, error in [
            ("(define value)", "invalid binding declaration"),
            ("(define 42u32 1u32)", "invalid binding declaration"),
            ("(define value (splice))", "invalid binding declaration"),
            ("(define value (splice 1u32 2u32))", "invalid binding declaration"),
            ("(define value (splice) 1u32)", "invalid binding declaration"),
        ]:
            with self.subTest(source=source):
                self.write("entry", source)
                self.invoke("--compile", "entry", error=error)

    def test_prohibited_bindings(self):
        for source, error in [
            ("(define outer (define inner 1u32))", "unexpected binding form"),
            ("(defmacro make () '(define value 1u32)) (make)", "unexpected binding form"),
            ("(defmacro make () '(splice (define value 1u32))) (make)", "unexpected binding form"),
            ("(defmacro head () 'define) ((head) value 1u32)", "unexpected binding form"),
            ("(defmacro name () 'value) (define (name) 1u32)", "invalid binding declaration"),
        ]:
            with self.subTest(source=source):
                self.write("entry", source)
                self.invoke("--compile", "entry", error=error)

    def test_caller_definition_resolves_private_value_from_imported_macro(self):
        self.write("provider", """
            (defmacro default-size () 'size)
            (define size 7u8)
        """)
        self.write("caller", """
            (import provider default-size)
            (define size 3u8)
            (define capacity (default-size))
            (record limits (member count u8 :default capacity))
            (export-cpp (header "Limits.h" limits))
        """)
        self.invoke("--compile", "caller", "provider", COMMON_SCALARS)
        self.assertIn("std::uint8_t count{7};", (self.root / "Limits.h").read_text())
        self.invoke("--check", "provider", "caller", COMMON_SCALARS)

    def test_imported_functions_types_and_local_shadowing(self):
        self.write("provider", """
            (define bad_name +)
            (define * -)
            (define publish export-cpp)
            (define payload detail)
            (enum mode (value idle) (value ready :serialized-name "enabled"))
            (define initial (mode 'ready))
            (record detail (member state mode) (member count i32))
            (define defaults (payload initial 7i32))
            (export-cpp (header "Detail.h" detail mode))
        """)
        self.write("consumer", """
            (import provider bad_name * payload defaults publish)
            (record values
              (member data (let ((u8 payload)) u8) :default defaults)
              (member alias i32 :default (bad_name 8i32 4i32))
              (member imported i32 :default (* 8i32 4i32))
              (member local i32 :default (let ((* bad_name)) (* 8i32 4i32))))
            (publish (header "Values.h" values))
        """)
        sources = ["consumer", "provider", COMMON_SCALARS]
        self.invoke("--compile", *sources)
        values = (self.root / "Values.h").read_text()
        self.assertIn("Detail data{Mode::Ready, 7};", values)
        self.assertIn("std::int32_t alias{12};", values)
        self.assertIn("std::int32_t imported{4};", values)
        self.assertIn("std::int32_t local{12};", values)
        self.invoke("--check", *reversed(sources))
        self.invoke("--compile", *reversed(sources))
        self.assertEqual((self.root / "Values.h").read_text(), values)
        self.invoke("--check", *sources)

        self.write("consumer", """
            (record values)
            (let ((export-cpp 1u8)) (export-cpp (header "Values.h" values)))
        """)
        self.invoke("--compile", "consumer", error="expected callable, got 1u8")

        self.write("consumer", "(define u8 (+ 1u8 2u8)) (record values (member data u8))")
        self.invoke("--compile", "consumer", error="expected type, got 3u8")

        self.write("consumer", "(import provider +)")
        self.invoke("--compile", "consumer", "provider", error="module 'provider' does not define '+'")

    def test_fundamental_member_requires_mapping_only_when_exported(self):
        record = "(define code u7) (record item (member value code))"
        self.write("entry", record)
        self.invoke("--compile", "entry")

        header = '(header "Item.h" item)'
        self.write("entry", f"{record} (export-cpp {header})")
        self.invoke("--compile", "entry", error="'u7' has no C++ owner for member value")

        mapping = '(map code "std::uint32_t" (map-header "cstdint"))'
        self.write("entry", f"{record} (export-cpp {mapping} {header})")
        self.invoke("--compile", "entry")
        item = (self.root / "Item.h").read_text()
        self.assertIn("#include <cstdint>", item)
        self.assertIn("std::uint32_t value{};", item)

    def test_lazy_definition_ignores_caller_let_bindings(self):
        self.write("caller", """
            (import provider delayed)
            (define total (let ((x 9u8)) (+ delayed x)))
            (record values
              (member combined u8 :default total)
              (member cached u8 :default delayed))
            (export-cpp (header "Values.h" values))
        """)
        self.write("provider", "(define delayed x) (define x 4u8)")

        self.invoke("--compile", "caller", "provider", COMMON_SCALARS)
        values = (self.root / "Values.h").read_text()
        self.assertIn("std::uint8_t combined{13};", values)
        self.assertIn("std::uint8_t cached{4};", values)
        self.invoke("--check", "provider", "caller", COMMON_SCALARS)

    def test_mutual_imports_with_macro_generated_declarations(self):
        self.write("user", """
            (import model value)
            (defmacro declare () '(splice (record extra) (record value)))
            (export-cpp (header "Value.h" value))
        """)
        self.write("model", "(import user declare) (declare)")
        self.invoke("--compile", "user", "model")
        self.assertIn("struct Value", (self.root / "Value.h").read_text())
        self.invoke("--check", "model", "user")

    def test_reports_missing_import_before_evaluating_definition(self):
        self.write("provider", "")
        self.write("entry", "(import provider missing) (define value missing)")
        self.invoke("--compile", "entry", "provider",
                    error="module 'provider' does not define 'missing'")

    def test_rejects_unused_transitive_import(self):
        self.write("provider", "(record value)")
        self.write("middle", "(import provider value)")
        self.write("entry", "(import middle value)")
        self.invoke("--compile", "entry", "middle", "provider",
                    error="module 'middle' does not define 'value'")

    def test_rejects_imports_after_other_forms(self):
        self.write("provider", "(record value)")
        for form in ["(record item)", "(define size 4u32)", "(defmacro declare () '(record item))"]:
            with self.subTest(form=form):
                self.write("entry", f"{form} (import provider value)")
                self.invoke("--compile", "entry", "provider", error="unexpected binding form")

    def test_repeated_and_conflicting_imports(self):
        self.write("left", "(record value)")
        self.write("right", "(record value)")
        self.write("entry", "(import left value) (import left value)")
        self.invoke("--compile", "entry", "left", "right")

        for conflict in ["(import right value)", "(record value)",
                         "(defmacro declare () '(record value)) (declare)"]:
            with self.subTest(conflict=conflict):
                self.write("entry", f"(import left value) {conflict}")
                self.invoke("--compile", "entry", "left", "right", error="duplicate binding 'value'")

    def test_evaluated_bounds_and_widths_match_literal_layout(self):
        def compile_values(low, high, width):
            self.write("values", f"""
                (define low -2i32)
                (define high 3u32)
                (integer-scalar q :signed true :bit-width 8u32 :minimum {low} :maximum {high})
                (integer-scalar index :signed false :bit-width {width})
                (packed-record flags (member index index))
                (export-cpp (header "Values.h" q index flags))
            """)
            self.invoke("--compile", "values")
            return (self.root / "Values.h").read_bytes()

        literal = compile_values("-2i32", "3u32", "4u32")
        self.assertEqual(compile_values("low", "high", "4u32"), literal)
        self.assertEqual(compile_values("-2i32", "3u32", "(+ 2u32 2u32)"), literal)

    def test_computed_widths_enforce_range(self):
        self.write("values", "(integer-scalar i :signed false :bit-width (+ 64u32 1u32))")
        self.invoke("--compile", "values", error="integer scalar bit width must be in the range 1..64")

    def test_bad_imports_and_definitions(self):
        self.write("entry", "")
        self.write("a", "(import b y) (define x y)")
        self.write("b", "(import a x) (define y x)")
        self.invoke("--compile", "entry", "a", "b", error="cyclic declaration: x -> y -> x")
        self.invoke("--compile", "a", error="Unknown Lispb module: b")
        self.write("a", "(define start x) (define x y) (define y x)")
        self.invoke("--compile", "a", error="cyclic declaration: x -> y -> x")
        self.write("a", '(record a) (record b) (export-cpp (header "A.h" a) (header "A.h" b))')
        self.invoke("--compile", "a", error="uplicate")
        self.assertFalse((self.root / "A.h").exists())


if __name__ == "__main__":
    unittest.main()
