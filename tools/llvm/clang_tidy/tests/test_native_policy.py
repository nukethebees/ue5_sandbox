import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest


class NativePolicyTests(unittest.TestCase):
    clang_tidy: str

    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="ioj native policy ")
        self.addCleanup(directory.cleanup)
        self.native = Path(directory.name) / "native"
        self.player = self.native / "player"
        self.player.mkdir(parents=True)
        shutil.copyfile("native/.clang-tidy", self.native / ".clang-tidy")
        self.source = self.player / "input.cpp"

    def audit(self, code, expected, extra_args=()):
        self.source.write_text(code, encoding="utf-8")
        run = subprocess.run(
            [self.clang_tidy, "--experimental-custom-checks", *extra_args, str(self.source), "--",
             "--driver-mode=cl", "/std:c++latest"], capture_output=True, text=True,
            encoding="utf-8", errors="replace",
        )
        output = run.stdout + run.stderr
        self.assertEqual(run.returncode, int(bool(expected)), output)
        actual = re.findall(r"([^:/\\\n]+):(\d+):\d+: error: [^\n]*?\[([^,\]]+),-warnings-as-errors\]", output)
        self.assertCountEqual([(name, int(line), check) for name, line, check in actual], expected, output)
        self.assertEqual(output.count(": error:"), len(expected), output)
        self.assertNotIn("[clang-tidy-config", output)

    def test_audit_database(self):
        if self.database is None:
            self.skipTest("available in the configured CTest audit tree")
        native = Path("native").resolve()
        files = {Path(row["file"]).resolve() for row in json.loads(self.database.read_text())}
        player = set((native / "player").rglob("*.cpp"))
        self.assertIn(native / "player/main.cpp", player)
        self.assertFalse(player - files, player - files)
        self.assertIn(native / "lispb/src/main.cpp", files)
        self.assertFalse(any(path.is_relative_to(native / "layout") for path in files))
        self.assertFalse(any(path.is_relative_to(native / "mesh_gen") for path in files))

    def test_preflight_requires_configured_checks(self):
        self.source.write_text("int main() {}\n", encoding="utf-8")
        policy = self.native / ".clang-tidy"
        for missing in (False, True):
            if missing:
                text = policy.read_text().replace("  - ioj-no-deque", "  - ioj-no-missing")
                policy.write_text(text, encoding="utf-8")
            run = subprocess.run([self.clang_tidy, "--experimental-custom-checks", "--verify-config",
                                  str(self.source), "--"], capture_output=True, text=True)
            self.assertEqual(run.returncode, int(missing), run.stdout + run.stderr)
            if missing:
                self.assertIn("unknown check 'ioj-no-missing'", run.stderr)

    def test_direct_storage_members(self):
        layout = self.native / "layout"
        layout.mkdir()
        (layout / "layout_record.h").write_text(
            "#include <optional>\n#include <functional>\n"
            "struct LayoutRecord { bool enabled; std::optional<int> value; };\n"
            "void visit(std::function<void()> callback);\n", encoding="utf-8")
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "flags.h").write_text("struct Vendor { bool state; };\n", encoding="utf-8")
        (self.player / "storage.h").write_text(
            "#include <optional>\n"
            "using Flag = bool;\n"
            "using Maybe = std::optional<int>;\n"
            "struct Record {\n"
            "  Flag const ready;\n"
            "  bool visible : 1;\n"
            "  Maybe value;\n"
            "  static bool shared;\n"
            "  Maybe* pointer;\n"
            "  bool& reference;\n"
            "};\n"
            "template<class T> class Owner { std::optional<T> payload; };\n",
            encoding="utf-8",
        )
        self.audit(
            '#include "layout/layout_record.h"\n#include "../third_party/flags.h"\n#include "storage.h"\n'
            "namespace app { template<class T> struct optional {}; }\n"
            "struct Wrapped { app::optional<int> value; Maybe const& reference; };\n"
            "bool evaluate(Maybe argument) {\n"
            "  bool local = argument.has_value();\n"
            "  return [local] { return local; }();\n"
            "}\n",
            [("storage.h", 5, "custom-no-bool-member"), ("storage.h", 6, "custom-no-bool-member"),
             ("storage.h", 7, "custom-no-optional-member"),
             ("storage.h", 12, "custom-no-optional-member"), ("layout_record.h", 4, "ioj-no-function")],
            extra_args=[f"--extra-arg=/I{self.native}"],
        )

    def test_enum_size_uses_range(self):
        self.audit(
            "enum class Small : unsigned { low = 0, high = 2 };\n"
            "enum class Sparse : unsigned { low = 0, high = 0x10000 };\n"
            "enum class Compact : unsigned char { low = 0, high = 2 };\n",
            [("input.cpp", 1, "performance-enum-size")],
            ("--warnings-as-errors=performance-enum-size",),
        )

    def test_standard_types(self):
        headers = ["deque", "list", "forward_list", "memory", "functional", "variant", "queue", "stack", "vector"]
        lines = [f"#include <{header}>" for header in headers]
        expected = []
        for name, args in (
            ("deque", "int"), ("list", "int"), ("forward_list", "int"),
            ("shared_ptr", "int"), ("weak_ptr", "int"), ("function", "void()"),
            ("move_only_function", "void()"), ("variant", "int, float"),
        ):
            check = "ioj-no-" + name.replace("_", "-")
            for declaration in (f"using T_{name} = std::{name}<{args}>;",
                                f"void use_{name}(std::vector<T_{name}> const&);"):
                lines.append(declaration)
                expected.append(("input.cpp", len(lines), check))
        for declaration, name in (
            ("auto owner = std::make_shared<int>(4);", "shared-ptr"),
            ("void discard() { std::make_shared<int>(); }", "shared-ptr"),
            ("auto bytes = sizeof(std::list<int>);", "list"),
            ("template<class T> int size(); auto width = size<std::deque<int>>();", "deque"),
            ("std::queue<int> queue;", "deque"),
            ("std::stack<int> stack;", "deque"),
            ("std::stack<int, std::list<int>> linked_stack;", "list"),
        ):
            lines.append(declaration)
            expected.append(("input.cpp", len(lines), "ioj-no-" + name))
        lines.append("std::stack<int, std::vector<int>> contiguous_stack;")
        self.audit("\n".join(lines), expected)

    def test_restricted_library_types(self):
        lines = ["#include <any>", "#include <future>", "#include <map>", "#include <set>",
                 "#include <regex>", "#include <vector>", "namespace lib = std;"]
        expected = []
        for name, spelling in (
            ("any", "any"), ("multimap", "multimap<int, int>"), ("multiset", "multiset<int>"),
            ("future", "future<int>"), ("promise", "promise<int>"),
            ("packaged_task", "packaged_task<int()>"), ("regex", "regex"),
        ):
            for declaration in (f"using T_{name} = lib::{spelling};",
                                f"void nested(std::vector<std::vector<T_{name}>> const&);"):
                lines.append(declaration)
                expected.append(("input.cpp", len(lines), "ioj-no-" + name.replace("_", "-")))
        for declaration, name in (
            ("auto erased = std::make_any<int>(1);", "any"),
            ("using SameRegex = std::basic_regex<char, std::regex_traits<char>>;", "regex"),
            ("using PmrSet = std::pmr::multiset<int>;", "multiset"),
        ):
            lines.append(declaration)
            expected.append(("input.cpp", len(lines), "ioj-no-" + name))
        lines.extend(["struct Traits : std::regex_traits<char> {};",
                      "std::basic_regex<char, Traits>* custom_regex;", "std::wregex* wide_regex;",
                      "std::shared_future<int>* shared_result;", "std::map<int, int> map;",
                      "namespace app { struct any {}; }", "app::any allowed;"])
        self.audit("\n".join(lines), expected)

    def test_restricted_function_references(self):
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "adapter.h").write_text(
            "#include <cstdlib>\ninline auto vendor_system = &std::system;\n", encoding="utf-8")
        lines = ['#include "../third_party/adapter.h"', "#include <functional>", "#include <future>",
                 "#include <ostream>", "namespace lib = std;", "using lib::bind_front;",
                 "int sum(int, int);", "namespace app { int system(int); void bind(); }",
                 "int system(int);", "void check(std::ostream& out) {"]
        expected = []
        for use in ("std::bind(sum, 1, 2);", "bind_front(sum, 1);", "lib::bind_back(sum, 2);",
                    "out << std::endl;", "std::endl(out);",
                    "auto manip = &std::endl<char, std::char_traits<char>>;",
                    "auto shell = &std::system;", '::system("");',
                    "std::async(std::launch::deferred, sum, 1, 2);"):
            lines.append(use)
            expected.append(("input.cpp", len(lines), "custom-no-restricted-function"))
        expected.append(("input.cpp", len(lines), "ioj-no-future"))
        lines.extend(["app::bind(); app::system(1); system(1); out << '\\n';", "}",
                      "template<class F> auto bind_callback(F f) { return lib::bind_front(f, 1); }"])
        expected.append(("input.cpp", len(lines), "custom-no-restricted-function"))
        lines.extend(["namespace app { struct Action {}; void bind_front(Action, int); }",
                      "template<class T> void bind_argument(T t) { bind_front(t, 1); }",
                      "void use_action() { bind_argument(app::Action{}); }"])
        self.audit("\n".join(lines), expected)

    def test_language_and_source_ownership(self):
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "api.h").write_text(
            "union Event { int key; };\nstruct Base { virtual void call(); };\n"
            "#define INHERIT(NAME) struct NAME : Base {}\n#define PASS(ARG) ARG\n"
            "#define RAISE() throw 1\n", encoding="utf-8")
        (self.player / "policy.h").write_text(
            '#include "../third_party/api.h"\n'
            "template<class T> struct Derived : T {};\n"
            "struct Child : Base { void call(); };\n"
            "union Local { int value; };\nstruct S { union { int i; float f; }; };\n"
            "void read(Event const&);\n", encoding="utf-8")
        self.audit(
            '#include "policy.h"\nINHERIT(External);\n'
            "void f() try {\n  RAISE();\n} catch (...) {\n  PASS(throw);\n}\n"
            "int key(Event& e) { return e.key; }\n",
            [("policy.h", 3, "custom-no-virtual"), ("policy.h", 4, "custom-no-union-declaration"),
             ("policy.h", 5, "custom-no-union-declaration"), ("policy.h", 6, "ioj-no-union"),
             ("input.cpp", 3, "custom-no-exceptions"), ("input.cpp", 5, "custom-no-exceptions"),
             ("input.cpp", 6, "custom-no-exceptions"), ("input.cpp", 8, "ioj-no-union"),
             ("input.cpp", 8, "ioj-no-union"), ("input.cpp", 8, "cppcoreguidelines-pro-type-union-access")],
        )

    def test_nonvirtual_inheritance_and_virtual_methods(self):
        self.audit(
            "struct Data { int value; };\n"
            "struct Derived : Data { void run(); };\n"
            "struct Interface { virtual void run() = 0; };\n"
            "struct Implementation : Interface { void run() override; };\n",
            [("input.cpp", 3, "custom-no-virtual"), ("input.cpp", 4, "custom-no-virtual")],
        )

    def test_virtuals_in_test_code(self):
        tests = self.player / "tests"
        tests.mkdir()
        self.source = tests / "input.cpp"
        support = self.player / "include" / "testing"
        support.mkdir(parents=True)
        (support / "fixture.h").write_text("struct Fixture { virtual void setup(); };\n", encoding="utf-8")
        (self.player / "production.h").write_text("struct Production { virtual void run(); };\n", encoding="utf-8")
        self.audit(
            '#include "../include/testing/fixture.h"\n'
            '#include "../production.h"\n'
            "struct TestCase : Fixture { void setup() override; };\n"
            "void fail() { throw 1; }\n",
            [("production.h", 1, "custom-no-virtual"), ("input.cpp", 4, "custom-no-exceptions")],
        )

    def test_memory_resource_virtuals(self):
        self.audit(
            "#include <memory_resource>\n"
            "using Resource = std::pmr::memory_resource;\n"
            "struct Allocator : Resource {\n"
            "  ~Allocator() override;\n"
            "  void* do_allocate(std::size_t, std::size_t) override;\n"
            "  void do_deallocate(void*, std::size_t, std::size_t) override;\n"
            "  bool do_is_equal(Resource const&) const noexcept override;\n"
            "  virtual void do_allocate(int);\n"
            "};\n"
            "Allocator::~Allocator() = default;\n"
            "void* Allocator::do_allocate(std::size_t, std::size_t) { return nullptr; }\n"
            "struct Other { virtual void do_deallocate(void*, std::size_t, std::size_t); };\n",
            [("input.cpp", 8, "custom-no-virtual"), ("input.cpp", 12, "custom-no-virtual")],
        )

    def test_macro_type_ownership(self):
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "bindings.h").write_text(
            "namespace std { template<class T> struct shared_ptr {}; }\n"
            "#define LIBRARY_FIELD(NAME) std::shared_ptr<int> NAME\n"
            "#define USER_FIELD(TYPE) TYPE field\n", encoding="utf-8")
        self.audit('#include "../third_party/bindings.h"\n'
                   "struct Config {\nLIBRARY_FIELD(handle);\nUSER_FIELD(std::shared_ptr<int>);\n};\n",
                   [("input.cpp", 4, "ioj-no-shared-ptr")])

    def test_permitted_code(self):
        self.audit("#include <memory>\n#include <vector>\n"
                   "namespace app { template<class T> struct list {}; }\n"
                   "struct Range { int begin; int end; };\n"
                   "app::list<int> items; std::vector<Range> ranges;\n"
                   "auto owner = std::make_unique<Range>();\n"
                   "void pass(void (*callback)() noexcept) { callback(); }\n", [])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--clang-tidy", default="clang-tidy")
    parser.add_argument("--database", type=Path)
    args = parser.parse_args()
    NativePolicyTests.clang_tidy = args.clang_tidy
    NativePolicyTests.database = args.database
    unittest.main(argv=[__file__])
