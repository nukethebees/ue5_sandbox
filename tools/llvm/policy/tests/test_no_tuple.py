from policy_test_support import PolicyTest, restricted_type


DECLARATIONS = """
#include <utility>
#include <tuple>
template<class T> void consume(T const&);
namespace user {
template<class... Ts> struct tuple { int x; int y; };
struct Point {};
template<std::size_t I> int get(Point);
}
namespace std {
template<> struct tuple_size<user::Point> : integral_constant<size_t, 2> {};
template<size_t I> struct tuple_element<I, user::Point> { using type = int; };
}
"""


class NoTupleTests(PolicyTest):
    check = restricted_type("std::tuple")
    dependency_source = """#include <utility>
#include <tuple>
using Borrowed = std::tuple<int, float>;
inline Borrowed dependency() { return {}; }
inline void implementation() { auto value = std::make_tuple(1, 2.f); }
"""

    def test_tuple_uses(self) -> None:
        self.assert_cases(DECLARATIONS, (
            ("local", "std::tuple<int, float> value;", 1),
            ("nested", "std::tuple<int, std::tuple<int, int>> value;", 1),
            ("ctad", "auto value = std::tuple{1, 2.f};", 1),
            ("factory", "auto value = std::make_tuple(1, 2.f);", 1),
            ("structured_binding", "auto [first, second] = std::make_tuple(1, 2.f);", 1),
            ("user_template", "user::tuple<int, int> value{}; auto const& ref = value; consume(ref);", 0),
            ("tuple_protocol", "auto [x,y] = user::Point{};", 0),
        ))

    def test_dependency_type_uses(self) -> None:
        vendor = self.root / "vendor"
        vendor.mkdir()
        (vendor / "dependency.h").write_text(self.dependency_source, encoding="utf-8")
        self.assert_cases('#include <dependency.h>\ntemplate<class T> void consume(T const&);', (
            ("external_binding", "auto [x,y] = dependency();", 0),
            ("external_alias", "Borrowed value = dependency();", 1),
            ("first_party_lambda", "auto f = [] { return std::make_tuple(1, 2.f); }; consume(f());", 2),
        ), args=("-isystem", str(vendor)))

    def test_tuple_factories(self) -> None:
        self.assert_cases(DECLARATIONS, (
            ("tie", "int x{}; float y{}; auto value = std::tie(x, y);", 1),
            ("forward", "auto value = std::forward_as_tuple(1, 2.f);", 1),
            ("cat", "auto value = std::tuple_cat(std::make_tuple(1), std::make_tuple(2.f));", 1),
            ("cat_expression", "consume(std::tuple_cat(std::make_tuple(1), std::make_tuple(2.f)));", 1),
            ("discarded_tie", "int x{}; float y{}; std::tie(x, y);", 1),
            ("discarded_forward", "std::forward_as_tuple(1, 2.f);", 1),
            ("discarded_cat", "std::tuple_cat();", 1),
            ("cat_consumes_arguments", "std::tuple_cat(std::make_tuple(1), std::make_tuple(2.f));", 1),
            ("tie_argument", "int x{}; consume(std::tie(x));", 1),
            ("forward_argument", "consume(std::forward_as_tuple(1, 2.f));", 1),
            ("pair_binding", "auto [x,y] = std::make_pair(1, 2.f);", 0),
        ))
        self.assert_cases(DECLARATIONS, (
            ("dependent_factory", "template<class T> void f(T t) { consume(std::make_tuple(t,t)); }", 1),
            ("factory_address", "auto maker = &std::make_tuple<int, float>;", 1),
        ), at_namespace_scope=True)
