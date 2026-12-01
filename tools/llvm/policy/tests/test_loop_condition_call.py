from policy_test_support import PolicyTest


CHECK = "ioj-loop-condition-call"
DECLARATIONS = """
int get_count();
int make_start();
void update();
struct Items {
    int size() const;
    int* begin() const;
    int* end() const;
};
Items get_items();
struct Index {
    bool operator<(Index) const;
    bool operator!=(Index) const;
    bool operator==(Index) const;
    Index& operator++();
};
Index get_end();
struct Predicate { bool operator()() const; };
struct Condition { explicit operator bool() const; };
struct Bound { operator int() const; };
Condition get_condition();
struct ProxyIndex {
    Condition operator!=(ProxyIndex) const;
    ProxyIndex& operator++();
};
"""


class LoopConditionCallTests(PolicyTest):
    check = CHECK
    subsystem = "simulation"

    def test_conditions_and_excluded_expressions(self) -> None:
        cases = (
            ("member", "for (int i = 0; i < items.size(); ++i) {}", 1),
            ("free", "for (int i = 0; i < get_count(); ++i) {}", 1),
            ("root_call", "for (; get_count();) {}", 1),
            ("condition_declaration", "for (; int count = get_count();) {}", 1),
            ("multiple_calls", "for (int i = 0; i < get_count() + items.size(); ++i) {}", 1),
            ("nested_calls", "for (int i = 0; i < get_items().size(); ++i) {}", 1),
            ("hoisted", "auto const count = items.size(); for (int i = 0; i < count; ++i) {}", 0),
            ("body", "for (int i = 0; i < 10; ++i) { update(); }", 0),
            ("initializer", "for (int i = make_start(); i < 10; ++i) {}", 0),
            ("increment", "for (int i = 0; i < 10; update()) {}", 0),
            ("range", "for (auto const& value : get_items()) {}", 0),
            ("while", "while (get_count()) {}", 0),
            ("do", "do {} while (get_count());", 0),
            ("empty_condition", "for (;;) {}", 0),
            ("operator_less", "Index end; for (Index i; i < end; ++i) {}", 0),
            ("operator_not_equal", "Index end; for (Index i; i != end; ++i) {}", 0),
            ("operator_equal", "Index end; for (Index i; i == end; ++i) {}", 0),
            ("operator_operand_call", "for (Index i; i < get_end(); ++i) {}", 1),
            ("explicit_operator_call", "Index end; for (Index i; i.operator<(end); ++i) {}", 1),
            ("function_object", "Predicate predicate; for (; predicate();) {}", 1),
            ("contextual_conversion", "Condition condition; for (; condition;) {}", 0),
            ("parenthesized_conversion", "Condition condition; for (; (condition);) {}", 0),
            ("comparison_conversion", "Bound bound; for (int i = 0; i < bound; ++i) {}", 0),
            ("comparison_proxy", "ProxyIndex end; for (ProxyIndex i; i != end; ++i) {}", 0),
            ("cast_conversion", "Condition condition; for (; static_cast<bool>(condition);) {}", 0),
            ("conversion_of_call", "for (; get_condition();) {}", 1),
            ("conversion_declaration", "for (; Condition condition = get_condition();) {}", 1),
            ("explicit_conversion", "Condition condition; for (; condition.operator bool();) {}", 1),
            ("explicit_bound_conversion", "Bound bound; for (int i = 0; i < bound.operator int(); ++i) {}", 1),
        )
        self.assert_cases(DECLARATIONS, cases, parameters="Items items")
