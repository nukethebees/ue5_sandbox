import os
from textwrap import dedent

from policy_test_support import CONFIG, PolicyTest, VIEWS, restricted_function, restricted_type


PAIR = restricted_type("std::pair")


class CompilerIntegrationTests(PolicyTest):
    def assert_config_error(self, config, message, *args):
        self.source.write_text("struct Record { bool field; };\n", encoding="utf-8")
        result = self.run_compiler(self.source, *args, config=config)
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 1, output)
        self.assertIn("error: " + message, output)
        self.assertNotIn("-Wioj-bool-member]", output)
        return output

    def test_required_configuration_argument(self):
        required = "ioj-policy requires exactly one nonempty config=<path> argument"
        argument = ("-Xclang", "-plugin-arg-ioj-policy", "-Xclang")
        self.assert_config_error(None, required)
        self.assert_config_error(None, required, *argument, "config=")
        self.assert_config_error(CONFIG, required, *argument, f"config={CONFIG}")

        mismatch = f"invalid ioj-policy configuration '{CONFIG}': config-sha256 mismatch"
        self.assert_config_error(CONFIG, mismatch, *argument, "config-sha256=" + "0" * 64)

    def test_configuration_file_errors(self):
        config = self.root / "missing.json"
        prefix = f"invalid ioj-policy configuration '{config}': "
        self.assert_config_error(config, prefix)
        config.write_text('{"types": }', encoding="utf-8")
        output = self.assert_config_error(config, prefix)
        self.assertRegex(output, r"\[1:\d+, byte=\d+\]")

        for text, detail in (
            ("[]", "expected a configuration object"),
            ("{}", "types: missing or not an array"),
            ('{"types": [], "types": []}', "duplicate key 'types'"),
            (r'{"types": [{"name": "a::T", "n\u0061me": "b::T"}]}', "duplicate key 'name'"),
        ):
            with self.subTest(text=text):
                config.write_text(text, encoding="utf-8")
                self.assert_config_error(config, prefix + detail)

    def test_invalid_restrictions(self):
        record = {"name": "lib::Record", "factories": ["lib::create"]}
        for sections, detail in (
            ({"extra": []}, "unknown section 'extra'"),
            ({"functions": {}}, "functions: missing or not an array"),
            ({"variables": [1]}, "variables[0]: expected a string"),
            ({"types": ["lib::Record"]}, "types[0]: expected an object"),
            ({"types": [{}]}, "types[0].name: expected a string"),
            ({"types": [dict(record, factory=[])]}, "types[0]: unknown key 'factory'"),
            ({"types": [dict(record, factories="lib::create")]}, "types[0].factories: expected an array"),
            ({"types": [dict(record, factories=[None])]}, "types[0].factories[0]: expected a string"),
            ({"types": [dict(record, name="::Record")]}, "types[0].name: invalid qualified name"),
            ({"types": [dict(record, name="lib::Record<int>")]}, "types[0].name: invalid qualified name"),
            ({"variables": ["lib::::state"]}, "variables[0]: invalid qualified name"),
            ({"variables": ["class::state"]}, "variables[0]: invalid qualified name"),
            ({"functions": [""]}, "functions[0]: invalid qualified name"),
            ({"functions": ["run"]}, "functions[0]: invalid qualified name"),
            ({"functions": ["lib::1run"]}, "functions[0]: invalid qualified name"),
            ({"functions": ["lib::run()"]}, "functions[0]: invalid qualified name"),
            ({"includes": [""]}, "includes[0]: expected a filename"),
            ({"includes": ["<iostream>"]}, "includes[0]: expected a filename"),
            ({"includes": ['"api.h"']}, "includes[0]: expected a filename"),
            ({"includes": ["api.h", "api.h"]}, "includes[1]: duplicate include"),
            ({"variables": ["lib::x", "lib::x"]}, "variables[1]: duplicate restriction"),
            ({"functions": ["lib::run", "lib::run"]}, "functions[1]: duplicate restriction"),
            ({"types": [record, record]}, "types[1].name: duplicate restriction"),
            ({"types": [dict(record, factories=["lib::create", "lib::create"])]},
             "types[0].factories[1]: duplicate restriction"),
            ({"types": [record, dict(record, name="lib::Other")]}, "types[1].factories[0]: duplicate restriction"),
            ({"types": [{"name": f"lib::Item{i}"} for i in range(64)]}, "types: at most 63 restrictions"),
        ):
            with self.subTest(sections=sections):
                config = self.write_config(**sections)
                self.assert_config_error(config, f"invalid ioj-policy configuration '{config}': {detail}")

    def test_removed_warning_groups(self):
        removed = ("ioj-pair", "ioj-tuple", "ioj-vector3d", "ioj-restricted-function",
                   "ioj-cout", "ioj-cerr", "ioj-iostream")
        self.audit("\n".join(f'#if __has_warning("-W{group}")\n#error Obsolete {group}\n#endif'
                             for group in removed), [])

    def test_independent_restriction_severities(self):
        (self.app / "api.h").write_text(
            "namespace lib { struct Record {}; void run(); extern int state; }\n", encoding="utf-8")
        self.source.write_text('#include "api.h"\nlib::Record value;\nvoid use() { lib::run(); (void)lib::state; }\n',
                               encoding="utf-8")
        config = self.write_config(types=[{"name": "lib::Record"}], functions=["lib::run"],
                                   variables=["lib::state"], includes=["api.h"])
        groups = ("ioj-restricted-types", "ioj-restricted-functions",
                  "ioj-restricted-variables", "ioj-restricted-includes")
        for group in groups:
            for flag in ("-Wno-", "-Wno-error="):
                with self.subTest(option=flag + group):
                    output, findings = self.compile(self.source, flag + group, config=config)
                    expected = [(other, "error") for other in groups if other != group]
                    if flag == "-Wno-error=":
                        expected.append((group, "warning"))
                    self.assertCountEqual([(f.rule, f.severity) for f in findings], expected, output)

    def test_scoped_type_category_pragma(self):
        config = self.write_config(types=[{"name": "lib::First"}, {"name": "lib::Second"}],
                                   functions=["lib::run"])
        self.audit(
            dedent("""\
                namespace lib { struct First {}; struct Second {}; void run(); }
                #pragma clang diagnostic push
                #pragma clang diagnostic ignored "-Wioj-restricted-types"
                void approved() { lib::First first; lib::Second second; lib::run(); }
                #pragma clang diagnostic pop
                lib::First first;
                lib::Second second;
                """),
            [("input.cpp", 4, restricted_function("lib::run")), ("input.cpp", 6, restricted_type("lib::First")),
             ("input.cpp", 7, restricted_type("lib::Second"))], config=config)

    def test_explicit_activation(self):
        self.source.write_text(dedent("""\
            #if !__has_warning("-Wioj-policy") || !__has_warning("-Wioj-bool-member")
            #error Missing IOJ warning groups
            #endif
            struct Record { bool field; };
            #if defined(EXPECT_ORDINARY_CLANG) && defined(IOJ_NATIVE_POLICY_ACTIVE)
            #error Inactive policy should not define its feature macro
            #elif !defined(EXPECT_ORDINARY_CLANG) && IOJ_NATIVE_POLICY_ACTIVE != 1
            #error Active policy must define its feature macro to 1
            #endif
            """), encoding="utf-8")
        for driver in (("g++", "cl") if os.name == "nt" else ("g++",)):
            with self.subTest(driver=driver):
                output, disabled = self.compile(self.source, "-DEXPECT_ORDINARY_CLANG", driver=driver, policy=False)
                self.assertEqual(disabled, [], output)
                output, ignored = self.compile(self.source, driver=driver, policy_warnings=False)
                self.assertEqual(ignored, [], output)
                output, enabled = self.compile(self.source, driver=driver, with_root=False)
                self.assertEqual([(f.line, f.rule, f.severity) for f in enabled],
                                 [(4, "ioj-bool-member", "error")], output)

    def test_transitive_external_provenance(self):
        vendor = self.ioj / "third_party"
        vendor.mkdir()
        (vendor / "result.h").write_text(
            dedent("""\
                #include <memory>
                #include <utility>
                #include <variant>
                namespace vendor {
                std::pair<int,int> get_result();
                struct State { std::variant<int,float> field; };
                State state();
                std::shared_ptr<int> owner();
                }
                """), encoding="utf-8")
        self.audit(
            dedent("""\
                #include "../third_party/result.h"
                void use() {
                  auto result = vendor::get_result();
                  auto copy = result;
                  auto const& ref = copy;
                  auto [x, y] = ref;
                  auto moved = std::move(copy);
                  auto state = vendor::state();
                  auto const& member = state.field;
                  auto member_copy = member;
                  auto owner = vendor::owner();
                  auto owner_copy = owner;
                  auto own_result = std::make_pair(1, 2);
                  auto own_pointer = std::make_shared<int>(42);
                  std::pair<int,int> explicit_copy = result;
                }
                struct Record { decltype(vendor::get_result()) field; };
                auto get_result() { return vendor::get_result(); }
                """),
            [("input.cpp", 13, PAIR), ("input.cpp", 14, restricted_type("std::shared_ptr")),
             ("input.cpp", 15, PAIR), ("input.cpp", 17, PAIR), ("input.cpp", 18, PAIR)],
        )

    def test_reassignment_discards_external_provenance(self):
        vendor = self.ioj / "third_party"
        vendor.mkdir()
        (vendor / "result.h").write_text(
            "#include <utility>\nstd::pair<int,int> external();\n", encoding="utf-8")
        self.audit(
            dedent("""\
                #include "../third_party/result.h"
                void use() {
                  auto result = external();
                  result = std::make_pair(3, 4);
                  auto copy = result;
                }
                """),
            [("input.cpp", 4, PAIR), ("input.cpp", 5, PAIR)],
        )

    def test_external_parameter_conversions(self):
        vendor = self.ioj / "third_party"
        vendor.mkdir()
        (vendor / "parameters.h").write_text(
            dedent("""\
                #include <functional>
                #include <variant>
                namespace library {
                void set(std::variant<int,float>);
                void bind(std::function<void()>);
                }
                """),
            encoding="utf-8")
        self.audit(
            dedent("""\
                #include "../third_party/parameters.h"
                void use() {
                  library::set(5);
                  library::bind([] {});
                  library::set(std::variant<int,float>(7));
                  library::bind(std::function<void()>{[] {}});
                }
                """),
            [("input.cpp", 5, restricted_type("std::variant")),
             ("input.cpp", 6, restricted_type("std::function"))],
        )

    def test_loop_carried_mutation_and_iteration_local_origin(self):
        vendor = self.ioj / "third_party"
        vendor.mkdir()
        (vendor / "result.h").write_text("#include <utility>\nstd::pair<int,int> external();\n",
                                          encoding="utf-8")
        self.audit(
            dedent("""\
                #include "../third_party/result.h"
                void carry() {
                  auto value = external();
                  for (int i = 0; i < 2; ++i) {
                    auto copy = value;
                    value = std::make_pair(1, 2);
                  }
                }
                void read() {
                  auto value = external();
                  for (int i = 0; i < 2; ++i) { auto copy = value; }
                }
                void fresh() {
                  for (int i = 0; i < 2; ++i) {
                    auto value = external();
                    auto copy = value;
                    value = std::make_pair(1, 2);
                  }
                }
                """),
            [("input.cpp", i, PAIR) for i in (5, 6, 17)],
        )

    def test_template_instantiation_ownership(self):
        vendor = self.ioj / "third_party"
        vendor.mkdir()
        (vendor / "adapter.h").write_text(
            dedent("""\
                #include <utility>
                struct Api { using Type = std::pair<int,int>; };
                template<class A> struct External { typename A::Type data; };
                """),
            encoding="utf-8")
        self.audit(
            dedent("""\
                #include "../third_party/adapter.h"
                template<class A> struct Local { typename A::Type data; };
                unsigned use_external() { return sizeof(External<Api>); }
                unsigned use_local() { return sizeof(Local<Api>); }
                unsigned use_again() { return sizeof(Local<Api>); }
                """),
            [("input.cpp", 2, PAIR)],
        )

    def test_alias_preserves_written_arguments_without_contaminating_canonical_type(self):
        self.audit(
            dedent("""\
                #include <utility>
                template<class> using Tag = int;
                using Owned = Tag<std::pair<int,int>>;
                int ordinary;
                """),
            [("input.cpp", 3, PAIR)],
        )

    def test_first_party_header_in_nested_vendor_namespace(self):
        vendor = self.ioj / "s7" / "third_party" / "s7"
        vendor.mkdir(parents=True)
        (vendor / "implementation.h").write_text(
            dedent("""\
                namespace library {
                struct Implementation { bool internal; };
                #include "project_hook.h"
                }
                """), encoding="utf-8")
        (self.app / "project_hook.h").write_text(
            "struct Hook { bool published; };\n", encoding="utf-8")
        self.audit('#include "s7/third_party/s7/implementation.h"\n',
                   [("project_hook.h", 1, "ioj-bool-member")],
                   ["-I", str(self.app), "-I", str(self.ioj)])

    def test_system_header_pragma_changes_ownership_mid_file(self):
        (self.app / "mixed.h").write_text(
            dedent("""\
                struct A { bool before; };
                #pragma clang system_header
                struct B { bool after; };
                """), encoding="utf-8")
        self.audit('#include "mixed.h"\n', [("mixed.h", 1, "ioj-bool-member")])

    def test_generated_header_and_test_exemptions(self):
        generated = self.root / "generated outputs"
        generated.mkdir()
        (generated / "record.h").write_text(
            "struct Record { bool generated_field; };\n", encoding="utf-8")
        testing = self.ioj / "app" / "tests"
        testing.mkdir()
        (testing / "fixture.h").write_text(
            dedent("""\
                // This file is autogenerated. Do not edit by hand.
                struct Fixture { virtual void run(); bool generated_field; };
                """), encoding="utf-8")
        self.audit(
            '#include <record.h>\n#include "tests/fixture.h"\n',
            [("record.h", 1, "ioj-bool-member"), ("fixture.h", 2, "ioj-bool-member")],
            ["-I", str(generated), "-Xclang", "-plugin-arg-ioj-policy", "-Xclang",
             f"generated-root={generated}"],
        )

    def test_lispb_test_exemptions(self):
        lispb = self.ioj / "lispb" / "tests"
        lispb.mkdir(parents=True)
        self.source = lispb / "input.cpp"
        self.audit(
            dedent("""\
                union Event { int key; };
                int use(Event event) { if (!event.key) { throw 1; } return event.key; }
                """), [])

    def test_clang_tidy_comment_does_not_silence_policy_error(self):
        self.audit("struct Flags { bool field; }; // NOLINT\n",
                   [("input.cpp", 1, "ioj-bool-member")])

    def test_simulation_error_under_werror(self):
        self.source = self.ioj / "simulation" / "input.cpp"
        self.source.parent.mkdir()
        self.source.write_text("int count();\nvoid f() { for (int i=0; i<count(); ++i) {} }\n",
                               encoding="utf-8")
        output, findings = self.compile(self.source, "-Werror")
        self.assertEqual([(f.file.name, f.line, f.rule, f.severity) for f in findings],
                         [("input.cpp", 2, "ioj-loop-condition-call", "error")], output)

    def test_scoped_diagnostic_pragma_at_macro_argument(self):
        self.audit(
            dedent("""\
                #define FIELD(type, name) type name
                #ifdef IOJ_NATIVE_POLICY_ACTIVE
                #pragma clang diagnostic push
                #pragma clang diagnostic ignored "-Wioj-bool-member"
                #endif
                struct Approved { FIELD(bool, first); virtual void evaluate(); };
                #ifdef IOJ_NATIVE_POLICY_ACTIVE
                #pragma clang diagnostic pop
                #endif
                struct Another { FIELD(bool, second); };
                """),
            [("input.cpp", 6, "ioj-virtual"), ("input.cpp", 10, "ioj-bool-member")])

    def test_per_rule_severity_overrides(self):
        self.source = self.ioj / "simulation" / "input.cpp"
        self.source.parent.mkdir()
        self.source.write_text(dedent("""\
            struct Flags { bool field; };
            int count();
            void scan() { for (int i = 0; i < count(); ++i) {} }
            """), encoding="utf-8")
        output, findings = self.compile(self.source, "-Wno-error=ioj-bool-member",
                                       "-Werror=ioj-loop-condition-call")
        self.assertCountEqual([(f.line, f.rule, f.severity) for f in findings],
                              [(1, "ioj-bool-member", "warning"),
                               (3, "ioj-loop-condition-call", "error")], output)

    def test_pch_creation_and_consumption(self):
        header = self.app / "prefix.h"
        pch = self.root / "prefix.pch"
        header.write_text("struct S { bool field; };\n", encoding="utf-8")
        output, bad = self.compile(header, "-x", "c++-header", "-o", str(pch), syntax_only=False)
        self.assertEqual([(f.file.name, f.line, f.rule) for f in bad],
                         [("prefix.h", 1, "ioj-bool-member")], output)
        self.assertFalse(pch.exists(), output)
        header.write_text(
            dedent("""\
                struct S { int field; };
                #ifdef IOJ_NATIVE_POLICY_ACTIVE
                #pragma clang diagnostic push
                #pragma clang diagnostic ignored "-Wioj-bool-member"
                #endif
                template<class T> struct Approved { T field; };
                #ifdef IOJ_NATIVE_POLICY_ACTIVE
                #pragma clang diagnostic pop
                #endif
                template<class T> struct Record { T field; };
                """), encoding="utf-8")
        output, clean = self.compile(header, "-x", "c++-header", "-o", str(pch), syntax_only=False)
        self.assertEqual(clean, [], output)
        self.assertTrue(pch.is_file(), output)
        self.audit(
            dedent("""\
                int read(S value) { return value.field; }
                struct Bad { bool field; };
                Approved<bool> approved;
                Record<bool> instantiated;
                """),
            [("input.cpp", 2, "ioj-bool-member"), ("prefix.h", 10, "ioj-bool-member")],
            ["-include-pch", str(pch)])

    def test_unity_uses_original_subsystem_and_view_scope(self):
        sim = self.ioj / "simulation"
        bench = self.ioj / "simulation_benchmark"
        sim.mkdir()
        bench.mkdir()
        (sim / "views.h").write_text(
            "#pragma once\n" + VIEWS + "\ninline void header_loop() { for (;;) { View v; resolve(); } }\n",
            encoding="utf-8")
        body = dedent("""\
            int count();
            void FUNC() {
              for (int i = 0; i < count(); ++i) { View v; resolve(); }
            }
            """)
        (sim / "sim.cpp").write_text('#include "views.h"\n' + body.replace("FUNC", "sim"), encoding="utf-8")
        (bench / "bench.cpp").write_text('#include "../simulation/views.h"\n' + body.replace("FUNC", "bench"),
                                         encoding="utf-8")
        expected = [("sim.cpp", 4, "ioj-loop-condition-call"), ("sim.cpp", 4, "ioj-loop-view-construction"),
                    ("sim.cpp", 4, "ioj-loop-view-accessor-call")]
        for source, expected_for_unit in ((sim / "sim.cpp", expected), (bench / "bench.cpp", [])):
            with self.subTest(source=source):
                output, findings = self.compile(source)
                self.assertCountEqual([(f.file.name, f.line, f.rule) for f in findings], expected_for_unit, output)
        self.source = self.root / "CMakeFiles" / "fixture.dir" / "Unity" / "unity_0_cxx.cxx"
        self.source.parent.mkdir(parents=True)
        self.audit(dedent(f"""\
            /* generated by CMake */

            #include "{(sim / "sim.cpp").as_posix()}"

            #include "{(bench / "bench.cpp").as_posix()}"
            """), expected)
