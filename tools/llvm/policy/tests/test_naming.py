from textwrap import dedent

from policy_test_support import PolicyTest


class NamingTests(PolicyTest):
    def test_function_and_variable_names(self):
        self.audit(
            dedent("""\
                struct Item {
                    int public_value;
                    int BadField;
                    int operator()() const;
                };
                int badFunction(int badParameter) {
                    auto [first_value, badBinding] = Item{};
                    return first_value + badBinding + badParameter;
                }
                int badFunction(int parameter);
                int axes_2d;
                """),
            [("input.cpp", line, "ioj-snake-case") for line in (3, 6, 6, 7)],
        )

    def test_type_names(self):
        self.audit(
            dedent("""\
                struct bad_record;
                struct bad_record {};
                enum class bad_enum { Value };
                template<class T> struct bad_template {};
                bad_template<int> instance;
                struct WorldAABB {};
                enum class Axis2DAction { Value };
                using value_type = WorldAABB;
                struct SDL_Window;
                """),
            [("input.cpp", line, "ioj-pascal-case") for line in (1, 3, 4)],
        )

    def test_expansion_statement_bindings(self):
        self.audit(
            dedent("""\
                void run() {
                    int values[2]{};
                    template for (auto value : values) {
                        (void)value;
                    }
                }
                """),
            [],
            extra_args=("-std=c++2c",),
        )

    def test_bool_and_field_names(self):
        self.audit(
            dedent("""\
                using Boolean = bool;
                struct Row { int value; };
                class Owner {
                    int unmarked;
                    int count_;
                    static int cache;
                protected:
                    int other;
                public:
                    int public_value;
                };
                void run(Boolean const& b_active, int b_count) {
                    auto b_ready = b_active;
                    auto b_number = b_count;
                }
                """),
            [("input.cpp", 4, "ioj-field-suffix"), ("input.cpp", 8, "ioj-field-suffix"),
             ("input.cpp", 12, "ioj-bool-prefix"), ("input.cpp", 13, "ioj-bool-prefix")],
        )

    def test_external_contracts(self):
        vendor = self.ioj / "third_party"
        vendor.mkdir()
        (vendor / "api.h").write_text(
            "struct external_base { virtual void Run() = 0; };\nvoid ExternalName();\n",
            encoding="utf-8",
        )
        self.source = self.ioj / "tests" / "input.cpp"
        self.source.parent.mkdir()
        self.audit(
            dedent("""\
                #include "../third_party/api.h"
                struct Derived : external_base { void Run() override; };
                void ExternalName() {}
                namespace ioj { extern "C" int IojGame_Start(); }
                """),
            [("input.cpp", 4, "ioj-snake-case")],
        )
