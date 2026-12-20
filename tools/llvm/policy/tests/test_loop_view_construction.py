from policy_test_support import PolicyTest, VIEWS


class LoopViewConstructionTests(PolicyTest):
    subsystem = "simulation"
    check = "ioj-loop-view-construction"

    def test_implicit_argument_conversion(self):
        self.assert_cases("namespace std { template<class T> struct span { span(T (&)[4]); }; }\n"
                          "void consume_span(std::span<int>);", (
            ("implicit", "int values[4]; for (;;) { consume_span(values); }", 0),
            ("explicit", "int values[4]; for (;;) { consume_span(std::span<int>{values}); }", 1),
        ))

    def test_range_loop_variable(self) -> None:
        self.assert_cases("""
namespace ioj {
struct TickCountdownView {
    TickCountdownView(int);
    TickCountdownView(TickCountdownView const&) = default;
    TickCountdownView(TickCountdownView&&) = default;
    ~TickCountdownView();
};
}
using View = ioj::TickCountdownView;
struct MovingViews {
    struct Iterator {
        View&& operator*() const;
        Iterator& operator++();
        bool operator!=(Iterator const&) const;
    };
    Iterator begin();
    Iterator end();
};
""", (
            ("conversion", "int values[2]{}; for (View view : values) {}", 1),
            ("reference_conversion", "int values[2]{}; for (View const& view : values) {}", 1),
            ("copy", "View views[]{1, 2}; for (View view : views) {}", 0),
            ("move", "MovingViews views; for (View view : views) {}", 0),
            ("reference", "View views[]{1, 2}; for (View const& view : views) {}", 0),
            ("initializer", "View views[]{1, 2}; for (View setup{1}; View view : views) {}", 0),
        ))

    def test_constructions(self) -> None:
        self.assert_cases(VIEWS, (
            ("for", "for (;;) { View v; }", 1),
            ("range", "int a[2]{}; for (int i : a) { View v{}; }", 1),
            ("while", "while (true) { View v(nullptr, 0); }", 1),
            ("do", "do { auto v = View{}; } while (true);", 1),
            ("temporary", "for (;;) { consume(View{}); }", 1),
            ("span", "for (;;) { std::span<int> s(nullptr, 0); }", 1),
            ("derived", "for (;;) { ioj::sim::DerivedView v; }", 1),
            ("aggregate", "for (;;) { ioj::PeriodicTickCountdownView v{}; }", 1),
            ("aggregate_parentheses", "std::span<int> s; for (;;) { ioj::PeriodicTickCountdownView v(s, s); }", 1),
            ("hoisted", "View v; for (;;) { consume(v); }", 0),
            ("ordinary", "for (;;) { OrdinaryView v; ioj::sim::ValueSnapshot snapshot{}; }", 0),
            ("copies", "View v; for (;;) { View copy(v); auto& ref = v; consume(v); }", 0),
            ("accessor", "for (;;) { auto v = resolve(); }", 0),
            ("braced_accessor", "for (;;) { auto const v{resolve()}; }", 0),
            ("initializer", "for (View v;;) {}", 0),
            ("nested_initializer", "for (;;) { for (View v;;) {} }", 1),
            ("lambda", "for (;;) { auto f = [] { View v; }; }", 0),
            ("immediate_lambda", "for (;;) { [] { View v; }(); }", 0),
            ("lambda_loop", "auto f = [] { for (;;) { View v; } };", 1),
            ("lambda_capture", "for (;;) { auto f = [v = View{}] {}; }", 1),
            ("local_method", "for (;;) { struct Local { void f() { View v; } }; }", 0),
            ("unevaluated", "for (;;) { (void)sizeof(View{}); (void)noexcept(View{}); }", 0),
            ("nested_loop", "for (;;) { while (true) { View v; } }", 1),
        ))
