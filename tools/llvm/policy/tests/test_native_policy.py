from textwrap import dedent

from policy_test_support import PolicyTest


class NativePolicyTests(PolicyTest):
    def test_console_io(self):
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "console.h").write_text("#include <iostream>\n", encoding="utf-8")
        code = dedent("""\
            #include "../third_party/console.h"
            #include <iostream>
            #define STREAM_HEADER <iostream>
            #include STREAM_HEADER
            namespace lib = std;
            using std::cerr;
            void use() {
                auto& output = lib::cout;
                cerr.flush();
            }
            void local(int cout, int cerr) { (void)(cout + cerr); }
            """)
        expected = [("input.cpp", 2, "ioj-iostream"), ("input.cpp", 4, "ioj-iostream"),
                    ("input.cpp", 8, "ioj-cout"), ("input.cpp", 9, "ioj-cerr")]
        self.audit(code, expected)
        for rule in ("ioj-iostream", "ioj-cout", "ioj-cerr"):
            with self.subTest(disabled=rule):
                self.audit(code, [finding for finding in expected if finding[2] != rule],
                           extra_args=[f"-Wno-{rule}"])

    def test_direct_storage_members(self):
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "flags.h").write_text("struct Vendor { bool state; };\n", encoding="utf-8")
        (self.player / "storage.h").write_text(
            dedent("""\
                #include <optional>
                using Flag = bool;
                using Maybe = std::optional<int>;
                struct Record {
                  Flag const ready;
                  bool visible : 1;
                  Maybe value;
                  static bool shared;
                  Maybe* pointer;
                  bool& reference;
                };
                template<class T> class Owner { std::optional<T> payload_; };
                """),
            encoding="utf-8",
        )
        self.audit(
            dedent("""\
                #include "../third_party/flags.h"
                #include "storage.h"
                #pragma clang diagnostic push
                #pragma clang diagnostic ignored "-Wioj-pascal-case"
                namespace app { template<class T> struct optional {}; }
                #pragma clang diagnostic pop
                struct Wrapped { app::optional<int> value; Maybe const& reference; };
                bool evaluate(Maybe argument) {
                  bool local = argument.has_value();
                  return [local] { return local; }();
                }
                """),
            [("storage.h", 5, "ioj-bool-member"), ("storage.h", 6, "ioj-bool-member"),
             ("storage.h", 7, "ioj-optional-member"), ("storage.h", 12, "ioj-optional-member")],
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
            check = "ioj-" + name.replace("_", "-")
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
            expected.append(("input.cpp", len(lines), "ioj-" + name))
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
                expected.append(("input.cpp", len(lines), "ioj-" + name.replace("_", "-")))
        for declaration, name in (
            ("auto erased = std::make_any<int>(1);", "any"),
            ("using SameRegex = std::basic_regex<char, std::regex_traits<char>>;", "regex"),
            ("using PmrSet = std::pmr::multiset<int>;", "multiset"),
        ):
            lines.append(declaration)
            expected.append(("input.cpp", len(lines), "ioj-" + name))
        lines.extend(["struct Traits : std::regex_traits<char> {};",
                      "std::basic_regex<char, Traits>* custom_regex;", "std::wregex* wide_regex;",
                      "std::shared_future<int>* shared_result;", "std::map<int, int> map;",
                      "#pragma clang diagnostic push",
                      '#pragma clang diagnostic ignored "-Wioj-pascal-case"',
                      "namespace app { struct any {}; }",
                      "#pragma clang diagnostic pop", "app::any allowed;"])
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
            expected.append(("input.cpp", len(lines), "ioj-restricted-function"))
        expected.append(("input.cpp", len(lines), "ioj-future"))
        lines.extend(["app::bind(); app::system(1); system(1); out << '\\n';", "}",
                      "template<class F> auto bind_callback(F f) { return lib::bind_front(f, 1); }"])
        expected.append(("input.cpp", len(lines), "ioj-restricted-function"))
        lines.extend(["namespace app { struct Action {}; void bind_front(Action, int); }",
                      "template<class T> void bind_argument(T t) { bind_front(t, 1); }",
                      "void use_action() { bind_argument(app::Action{}); }"])
        self.audit("\n".join(lines), expected)

    def test_language_and_source_ownership(self):
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "api.h").write_text(
            dedent("""\
                union Event { int key; };
                struct Base { virtual void call(); };
                #define INHERIT(NAME) struct NAME : Base {}
                #define PASS(ARG) ARG
                #define RAISE() throw 1
                """), encoding="utf-8")
        (self.player / "policy.h").write_text(
            dedent("""\
                #include "../third_party/api.h"
                template<class T> struct Derived : T {};
                struct Child : Base { void call(); };
                union Local { int value; };
                struct S { union { int i; float f; }; };
                void read(Event const&);
                """), encoding="utf-8")
        self.audit(
            dedent("""\
                #include "policy.h"
                INHERIT(External);
                void f() try {
                  RAISE();
                } catch (...) {
                  PASS(throw);
                }
                int key(Event& e) { return e.key; }
                """),
            [("policy.h", 3, "ioj-virtual"), ("policy.h", 4, "ioj-union-declaration"),
             ("policy.h", 5, "ioj-union-declaration"), ("policy.h", 6, "ioj-union"),
             ("input.cpp", 3, "ioj-exceptions"), ("input.cpp", 5, "ioj-exceptions"),
             ("input.cpp", 6, "ioj-exceptions"), ("input.cpp", 8, "ioj-union"),
             ("input.cpp", 8, "ioj-union"), ("input.cpp", 8, "ioj-union-access")],
        )

    def test_nonvirtual_inheritance_and_virtual_methods(self):
        self.audit(
            dedent("""\
                struct Data { int value; };
                struct Derived : Data { void run(); };
                struct Interface { virtual void run() = 0; };
                struct Implementation : Interface { void run() override; };
                """),
            [("input.cpp", 3, "ioj-virtual"), ("input.cpp", 4, "ioj-virtual")],
        )

    def test_union_typedef_pointer_access(self):
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "event.h").write_text("typedef union Event { int key; } VendorEvent;\n", encoding="utf-8")
        self.audit(
            dedent("""\
                #include "../third_party/event.h"
                int read(VendorEvent const* event) { return event->key; }
                """),
            [("input.cpp", 2, "ioj-union"), ("input.cpp", 2, "ioj-union"),
             ("input.cpp", 2, "ioj-union-access")],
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
            dedent("""\
                #include "../include/testing/fixture.h"
                #include "../production.h"
                struct TestCase : Fixture { void setup() override; };
                void fail() { throw 1; }
                """),
            [("production.h", 1, "ioj-virtual"), ("input.cpp", 4, "ioj-exceptions")],
        )

    def test_memory_resource_virtuals(self):
        self.audit(
            dedent("""\
                #include <memory_resource>
                using Resource = std::pmr::memory_resource;
                struct Allocator : Resource {
                  ~Allocator() override;
                  void* do_allocate(std::size_t, std::size_t) override;
                  void do_deallocate(void*, std::size_t, std::size_t) override;
                  bool do_is_equal(Resource const&) const noexcept override;
                  virtual void do_allocate(int);
                };
                Allocator::~Allocator() = default;
                void* Allocator::do_allocate(std::size_t, std::size_t) { return nullptr; }
                struct Other { virtual void do_deallocate(void*, std::size_t, std::size_t); };
                """),
            [("input.cpp", 8, "ioj-virtual"), ("input.cpp", 12, "ioj-virtual")],
        )

    def test_macro_type_ownership(self):
        vendor = self.native / "third_party"
        vendor.mkdir()
        (vendor / "bindings.h").write_text(
            dedent("""\
                namespace std { template<class T> struct shared_ptr {}; }
                #define LIBRARY_FIELD(NAME) std::shared_ptr<int> NAME
                #define USER_FIELD(TYPE) TYPE field
                """), encoding="utf-8")
        self.audit(
            dedent("""\
                #include "../third_party/bindings.h"
                struct Config {
                LIBRARY_FIELD(handle);
                USER_FIELD(std::shared_ptr<int>);
                };
                """),
            [("input.cpp", 4, "ioj-shared-ptr")])

    def test_permitted_code(self):
        self.audit(
            dedent("""\
                #include <memory>
                #include <vector>
                #pragma clang diagnostic push
                #pragma clang diagnostic ignored "-Wioj-pascal-case"
                namespace app { template<class T> struct list {}; }
                #pragma clang diagnostic pop
                struct Range { int begin; int end; };
                app::list<int> items; std::vector<Range> ranges;
                auto owner = std::make_unique<Range>();
                void pass(void (*callback)() noexcept) { callback(); }
                """), [])
