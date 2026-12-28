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
        completed = subprocess.run([EXECUTABLE, "fmt", "all", *args], cwd=self.root, capture_output=True)
        self.assertEqual(completed.returncode, status, completed)
        return completed

    def test_bad_configuration_preserves_input(self):
        source = self.root / "sample.lispb"
        original = b"(record   foo)"
        source.write_bytes(original)
        (self.root / ".lispb-format").write_text("(format :line-length 0u32)")
        error = self.fmt(source, status=2).stderr
        self.assertIn(b".lispb-format:1:", error)
        self.assertIn(b"expected a positive integer", error)
        self.assertEqual(source.read_bytes(), original)

    def test_layout_and_idempotence(self):
        directory = self.root / "sub"
        directory.mkdir()
        source = directory / "input.lispb"
        source.write_bytes(b'(record   foo :value (item   x) :other 0x001u32)\n\n\n(short   expr); keep\n')
        (self.root / ".lispb-format").write_text("(format :line-length 0x18u32 :indent-width 0b11u32)")
        (directory / ".lispb-format").write_text("(invalid)")
        self.fmt(source)
        self.assertEqual(source.read_bytes(),
                         b'(record foo\n   :value (item x)\n   :other 0x001u32)\n\n(short expr) ; keep\n')
        timestamp = source.stat().st_mtime_ns
        self.fmt(source)
        self.assertEqual(source.stat().st_mtime_ns, timestamp)

    def test_list_width_does_not_replace_leaf_width(self):
        source = self.root / "widths.lispb"
        (self.root / ".lispb-format").write_text("(format :line-length 16u32)")
        source.write_bytes(b"(one two (three four))")
        for _ in range(2):
            self.fmt(source)
            self.assertEqual(source.read_bytes(), b"(one two\n  (three four))\n")

    def test_long_import(self):
        source = self.root / "imports.lispb"
        (self.root / ".lispb-format").write_text("(format :line-length 24u32)")
        source.write_text("(import provider first second third)\n(import other single)\n")
        self.fmt(source)
        self.assertEqual(source.read_text(),
                         "(import provider\n  first\n  second\n  third)\n(import other single)\n")

    def test_reader_prefixes_round_trip(self):
        source = self.root / "quote.lispb"
        source.write_bytes(b"(expression   `(/ input ,(* 2u32 4u32)))\n(quote 'name)\n"
                           b"(one :value  \t(+  1u32 2u32) ((quote other)  3u32))\n"
                           b"(two :value  ; keep  \n\t(+  3u32 4u32) :other\n5u32)\n")
        expected = (b"(expression `(/ input ,(* 2u32 4u32)))\n(quote 'name)\n"
                    b"(one :value  \t(+ 1u32 2u32) ((quote other) 3u32))\n"
                    b"(two\n  :value  ; keep  \n\t(+ 3u32 4u32)\n  :other\n5u32)\n")
        for _ in range(2):
            self.fmt(source)
            self.assertEqual(source.read_bytes(), expected)

    def test_literals_and_comments(self):
        source = self.root / "test.lispb"
        raw = b'#cpp{\r\n  ";()"   \r\n}cpp#'
        literal = br'"x\n\";y"'
        source.write_bytes(b'(one  ; comment   \n ; documentation\n\n :value '+literal+b' :code '+raw+b' ; final\n)')
        self.fmt(source)
        self.assertEqual(source.read_bytes(), b'(one ; comment\n  ; documentation\n\n  :value '+literal+b'\n  :code '+raw+b' ; final\n)\n')

    def test_embedded(self):
        path = self.root / "example.cpp"
        prefix = (b'// R"lispb(()lispb"\r\n/* R"lispb(()lispb" */\r\n'
                  br'auto s = "R\"lispb( x )lispb\"";' + b'\r\n'
                  b'auto other = R"x(R"lispb( ( x ) )lispb")x";\r\n')
        block = b'    auto data = u8R"lispb(\r\n( foo   bar )\r\n)lispb";\r\n'
        path.write_bytes(prefix + block)
        self.fmt(path)
        expected = prefix + b'    auto data = u8R"lispb(\r\n      (foo bar)\r\n    )lispb";\r\n'
        self.assertEqual(path.read_bytes(), expected)
        broken = block + b'auto invalid = R"lispb(()lispb";'
        path.write_bytes(broken)
        self.assertIn(b"example.cpp:4:", self.fmt(path, status=2).stderr)
        self.assertEqual(path.read_bytes(), broken)

    def test_invalid_configuration(self):
        for config in ["(format :unknown 1u32)", "(format :indent-width 0u32)",
                       "(format :line-length 2u32 :line-length 3u32)", "(format :indent-width)",
                       "(format :line-length 999999999999u64)", "(format) (format)",
                       "(format :line-length 1e2f64)", "(format :indent-width -3i32)",
                       "(format :indent-width 3f64)"]:
            (self.root / ".lispb-format").write_text(config)
            self.assertIn(b".lispb-format", self.fmt(".", status=2).stderr)

    def test_numeric_spellings(self):
        source = self.root / "numbers.lispb"
        source.write_bytes(b"(values   010u32 -0xFFi32 +0b1010u32 .5f32 5f64 1e3f64 1e3f32)\n")
        self.fmt(source)
        self.assertEqual(source.read_bytes(), b"(values 010u32 -0xFFi32 +0b1010u32 .5f32 5f64 1e3f64 1e3f32)\n")
        for token in [b"5.0f", b"5", b"5.0", b"5e2"]:
            with self.subTest(token=token):
                original = b"(values " + token + b")\n"
                source.write_bytes(original)
                self.assertIn(b"numbers.lispb:1:9:", self.fmt(source, status=2).stderr)
                self.assertEqual(source.read_bytes(), original)

if __name__ == "__main__":
    unittest.main()
