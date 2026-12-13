import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

EXECUTABLE = Path(sys.argv.pop(1)).resolve()


class FormatterTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

    def fmt(self, *args, status=0):
        completed = subprocess.run([EXECUTABLE, "fmt", *args], cwd=self.root, capture_output=True)
        self.assertEqual(completed.returncode, status, completed)
        return completed

    def test_recursive_layout_and_check(self):
        directory = self.root / "sub"
        directory.mkdir()
        source = directory / "input.lispb"
        source.write_bytes(b'(record   Foo :value (item   x) :other 0x001)\n\n\n(short   expr); keep\n')
        (self.root / ".lispb-format").write_text("(format :line-length 0x18 :indent-width 0b11)")
        (directory / ".lispb-format").write_text("(invalid)")
        before = source.read_bytes()
        self.fmt("--check", ".", status=1)
        self.assertEqual(source.read_bytes(), before)
        self.fmt(".")
        self.assertEqual(source.read_bytes(),
                         b'(record Foo\n   :value (item x)\n   :other 0x001)\n\n(short expr) ; keep\n')
        timestamp = source.stat().st_mtime_ns
        self.fmt("--check", ".")
        self.fmt(".")
        self.assertEqual(source.stat().st_mtime_ns, timestamp)

    def test_long_import(self):
        source = self.root / "imports.lispb"
        (self.root / ".lispb-format").write_text("(format :line-length 24)")
        source.write_text("(import provider first second third)\n(import other single)\n")
        self.fmt(source)
        self.assertEqual(source.read_text(),
                         "(import provider\n  first\n  second\n  third)\n(import other single)\n")
        self.fmt("--check", source)

    def test_reader_prefixes_round_trip(self):
        source = self.root / "quote.lispb"
        source.write_text("(expression   `(/ input ,(* 2 4)))\n(quote 'name)\n")
        self.fmt(source)
        self.assertEqual(source.read_text(), "(expression `(/ input ,(* 2 4)))\n(quote 'name)\n")
        self.fmt("--check", source)

    def test_literals_and_comments(self):
        source = self.root / "test.lispb"
        raw = b'#cpp{\r\n  ";()"   \r\n}cpp#'
        literal = br'"x\n\";y"'
        source.write_bytes(b'(one  ; comment   \n ; documentation\n\n :value '+literal+b' :code '+raw+b' ; final\n)')
        self.fmt(source)
        self.assertEqual(source.read_bytes(), b'(one ; comment\n  ; documentation\n\n  :value '+literal+b'\n  :code '+raw+b' ; final\n)\n')
        self.fmt(source, "--check")

    def test_embedded(self):
        path = self.root / "example.cpp"
        prefix = (b'// R"lispb(()lispb"\r\n/* R"lispb(()lispb" */\r\n'
                  br'auto s = "R\"lispb( x )lispb\"";' + b'\r\n'
                  b'auto other = R"x(R"lispb( ( x ) )lispb")x";\r\n')
        block = b'    auto data = u8R"lispb(\r\n( foo   bar )\r\n)lispb";\r\n'
        path.write_bytes(prefix + block)
        self.fmt("cpp", "--check", ".", status=1)
        self.fmt("all", ".")
        expected = prefix + b'    auto data = u8R"lispb(\r\n      (foo bar)\r\n    )lispb";\r\n'
        self.assertEqual(path.read_bytes(), expected)
        self.fmt("cpp", path, "--check")
        broken = block + b'auto invalid = R"lispb(()lispb";'
        path.write_bytes(broken)
        self.assertIn(b"example.cpp:4:", self.fmt("cpp", path, status=2).stderr)
        self.assertEqual(path.read_bytes(), broken)

    def test_invalid_configuration(self):
        for config in ["(format :unknown 1)", "(format :indent-width 0)",
                       "(format :line-length 2 :line-length 3)", "(format :indent-width)",
                       "(format :line-length 999999999999)", "(format) (format)",
                       "(format :line-length 1e2)", "(format :indent-width -3)",
                       "(format :indent-width 3f64)"]:
            (self.root / ".lispb-format").write_text(config)
            self.assertIn(b".lispb-format", self.fmt(".", status=2).stderr)

    def test_numeric_spellings(self):
        source = self.root / "numbers.lispb"
        source.write_bytes(b"(values   010 -0xFF +0b1010 .5f32 5f64 1e3 1e3f32)\n")
        self.fmt(source)
        self.assertEqual(source.read_bytes(), b"(values 010 -0xFF +0b1010 .5f32 5f64 1e3 1e3f32)\n")
        source.write_bytes(b"(values 5.0f)\n")
        self.assertIn(b"numbers.lispb:1:9:", self.fmt(source, status=2).stderr)
        self.assertEqual(source.read_bytes(), b"(values 5.0f)\n")

    def test_expanded_syntax_is_equivalent(self):
        project = self.root / "project.lispb"
        project.write_text('(lispb-project :language-version 2 :project-root "." '
                           ':unreal-project-root "." (module widgets "widgets.lispb" '
                           ':output-root (build-path "generated")))')
        source = self.root / "widgets.lispb"
        source.write_text('(widget-library Test::Widgets (function  empty (params) '
                          '; empty widget\n (::Test::Widget)))')
        command = [EXECUTABLE, project, "--expand", "widgets"]
        before = subprocess.check_output(command, cwd=self.root)
        self.fmt("--check", source, status=1)
        self.fmt(".")
        self.assertEqual(subprocess.check_output(command, cwd=self.root), before)
        self.fmt("--check", ".")


if __name__ == "__main__":
    unittest.main()
