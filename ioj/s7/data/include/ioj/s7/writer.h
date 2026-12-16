#pragma once

#include <ioj/aggregate_fields.h>
#include <ioj/constrained_value.h>
#include <ioj/enum_traits.h>
#include <ioj/packed_value.h>
#include <ioj/rotator_types.h>
#include <ioj/s7/record_field.h>
#include <ioj/s7/record_schema.h>
#include <ioj/s7/source_format.h>
#include <ioj/vector.h>

#include <lispb/syntax/form_builder.h>
#include <lispb/syntax/sexpr_renderer.h>

#include <array>
#include <concepts>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ioj::s7 {
using lispb::Expr;
using lispb::SExprIR;

template <typename T>
concept Record = requires { RecordSchema<T>::field_names; };

template <Record T>
void for_each_record_field(auto&& visit, T const& value, auto const&... others) {
    constexpr auto& names{RecordSchema<T>::field_names};
    static constexpr auto const& [... indices]{field_indices<names.size()>};
    template for (constexpr auto index : {indices...}) {
        if constexpr (!names[index].empty()) {
            visit(names[index], record_field<index>(value), record_field<index>(others)...);
        }
    }
}

template <std::integral T>
auto write(SExprIR& ir, T const value) -> Expr {
    if constexpr (std::same_as<T, bool>) {
        return ir.atom(value ? literals::true_value : literals::false_value);
    } else {
        return ir.atom(value);
    }
}

template <std::floating_point T>
auto write(SExprIR& ir, T const value) -> Expr {
    return ir.atom(format_real(value));
}

template <typename T>
    requires std::is_enum_v<T>
auto write(SExprIR& ir, T const value) -> Expr {
    return ir.quote(to_serialized_string(value));
}

inline auto write(SExprIR& ir, std::string const& value) -> Expr {
    return ir.string(value);
}

template <packed::ScalarValue T>
auto write(SExprIR& ir, T const value) -> Expr {
    return write(ir, value.value());
}

template <typename T, ConstrainedValuePolicy Policy>
auto write(SExprIR& ir, ConstrainedValue<T, Policy> const& value) -> Expr {
    return write(ir, value.ref());
}

template <typename T, std::size_t N>
auto write(SExprIR& ir, Vector<T, N> const& value) -> Expr {
    auto form{ir.form(std::floating_point<T> ? "float-vector" : "int-vector")};
    for (auto component : value.elements) {
        form.add(write(ir, component));
    }
    return form.build();
}

inline auto write(SExprIR& ir, Rotator3d const& rotation) -> Expr {
    auto form{ir.form("float-vector")};
    form.add(write(ir, rotation.pitch));
    form.add(write(ir, rotation.yaw));
    form.add(write(ir, rotation.roll));
    return form.build();
}

template <Record T>
auto write(SExprIR& ir, T const& value, std::string_view constructor = RecordSchema<T>::tag)
    -> Expr;

template <typename T>
auto write(SExprIR& ir, std::optional<T> const& value) -> Expr;

auto write_list(SExprIR& ir, auto const& values) -> Expr;

template <typename T>
auto write(SExprIR& ir, std::vector<T> const& values) -> Expr {
    return write_list(ir, values);
}

template <typename T, std::size_t N>
auto write(SExprIR& ir, std::array<T, N> const& values) -> Expr {
    return write_list(ir, values);
}

auto write_list(SExprIR& ir, auto const& values) -> Expr {
    auto form{ir.form("list")};
    for (auto const& value : values) {
        form.add(write(ir, value));
    }
    return form.build();
}

template <typename T>
auto write(SExprIR& ir, std::optional<T> const& value) -> Expr {
    return value ? write(ir, *value) : ir.atom(":none");
}

template <Record T>
auto write(SExprIR& ir, T const& value, std::string_view constructor) -> Expr {
    auto form{ir.form(constructor)};
    for_each_record_field(
        [&](std::string_view name, auto const& member) {
            auto const field{write(ir, member)};
            if constexpr (requires { requires RecordSchema<T>::positional; }) {
                form.add(field);
            } else {
                form.field(name, field);
            }
        },
        value);
    return form.build();
}

template <typename T>
auto serialize(T const& value) -> std::string {
    SExprIR ir;
    auto const expression{write(ir, value)};
    return lispb::SExprRenderer{ir}.render(expression);
}
}
