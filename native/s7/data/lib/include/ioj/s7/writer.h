#pragma once

#include <ioj/aggregate_fields.h>
#include <ioj/constrained_value.h>
#include <ioj/enum_traits.h>
#include <ioj/frequency.h>
#include <ioj/rotator_types.h>
#include <ioj/s7/record_field.h>
#include <ioj/s7/record_schema.h>
#include <ioj/s7/source_format.h>
#include <ioj/vector.h>

#include <lispb/syntax/form_builder.h>
#include <lispb/syntax/sexpr_renderer.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

namespace ioj::s7 {
using lispb::Expr;
using lispb::SExprIR;

template <typename T>
struct TypeWriter;

template <typename T>
auto write(SExprIR& ir, T const& value) -> Expr {
    return TypeWriter<T>::write(ir, value);
}

template <typename T>
auto equivalent(T const& value, T const& base) -> bool {
    if constexpr (requires { TypeWriter<T>::equivalent(value, base); }) {
        return TypeWriter<T>::equivalent(value, base);
    } else {
        return value == base;
    }
}

class PropertyWriter {
  public:
    PropertyWriter(SExprIR& ir, lispb::FormBuilder& form)
        : ir_{ir}
        , form_{form} {}

    template <typename T>
    void operator()(std::string_view key, T const& value, T const* base = nullptr) const {
        if constexpr (requires { TypeWriter<T>::omitted(value); }) {
            if (!base && TypeWriter<T>::omitted(value)) {
                return;
            }
        }

        if (!base || !s7::equivalent(value, *base)) {
            form_.field(key, s7::write(ir_, value));
        }
    }

  private:
    SExprIR& ir_;
    lispb::FormBuilder& form_;
};

template <typename T>
struct RecordWriter {
    using Schema = RecordSchema<T>;

    static void properties(T const& value, T const* base, auto&& visit) {
        static constexpr auto const& [... indices]{field_indices<Schema::field_names.size()>};
        template for (constexpr auto index : {indices...}) {
            constexpr auto name{Schema::field_names[index]};
            if constexpr (!name.empty()) {
                auto const& field{record_field<index>(value)};
                auto const& original{record_field<index>(base ? *base : value)};
                visit(name, field, base ? &original : nullptr);
            }
        }
    }

    static auto write(SExprIR& ir, T const& value) -> Expr {
        auto form{ir.form(Schema::tag)};
        if constexpr (requires { requires Schema::positional; }) {
            properties(value, nullptr, [&](std::string_view, auto const& member, auto const*) {
                form.add(s7::write(ir, member));
            });
        } else {
            properties(value, nullptr, PropertyWriter{ir, form});
        }

        return form.build();
    }

    static auto equivalent(T const& value, T const& base) -> bool {
        auto result{true};
        properties(value, &base, [&](std::string_view, auto const& member, auto const* original) {
            result = result && s7::equivalent(member, *original);
        });
        return result;
    }
};

template <typename T>
    requires requires { requires RecordSchema<T>::writable; }
struct TypeWriter<T> : RecordWriter<T> {};

template <std::integral T>
struct TypeWriter<T> {
    static auto write(SExprIR& ir, T const value) -> Expr {
        if constexpr (std::same_as<T, bool>) {
            return ir.atom(value ? literals::true_value : literals::false_value);
        } else {
            return ir.atom(value);
        }
    }
};

template <std::floating_point T>
struct TypeWriter<T> {
    static auto write(SExprIR& ir, T const value) -> Expr { return ir.atom(format_real(value)); }
};

template <typename T>
    requires std::is_enum_v<T>
struct TypeWriter<T> {
    static auto write(SExprIR& ir, T const value) -> Expr {
        return ir.quote(to_serialized_string(value));
    }
};

template <>
struct TypeWriter<std::string> {
    static auto write(SExprIR& ir, std::string const& value) -> Expr { return ir.string(value); }
};

template <typename T, ConstrainedValuePolicy Policy>
struct TypeWriter<ConstrainedValue<T, Policy>> {
    static auto write(SExprIR& ir, ConstrainedValue<T, Policy> const& value) -> Expr {
        return s7::write(ir, value.ref());
    }
    static auto equivalent(ConstrainedValue<T, Policy> const& value,
                           ConstrainedValue<T, Policy> const& base) -> bool {
        return s7::equivalent(value.ref(), base.ref());
    }
};

template <typename T>
    requires requires(typename T::value_type value, T const object) {
        requires std::integral<typename T::value_type>;
        { T::is_valid_value(value) } -> std::same_as<bool>;
        { object.value() } -> std::same_as<typename T::value_type>;
        object.raw_value();
    }
struct TypeWriter<T> {
    static auto write(SExprIR& ir, T const value) -> Expr { return s7::write(ir, value.value()); }
};

template <typename T>
struct TypeWriter<std::optional<T>> {
    static auto write(SExprIR& ir, std::optional<T> const& value) -> Expr {
        return value ? s7::write(ir, *value) : ir.atom(":none");
    }
    static auto equivalent(std::optional<T> const& value, std::optional<T> const& base) -> bool {
        return value.has_value() == base.has_value() && (!value || s7::equivalent(*value, *base));
    }
};

template <typename T>
struct TypeWriter<std::vector<T>> {
    static auto write(SExprIR& ir, std::vector<T> const& values) -> Expr {
        auto result{ir.form("list")};
        for (auto const& value : values) {
            result.add(s7::write(ir, value));
        }
        return result.build();
    }
    static auto equivalent(std::vector<T> const& value, std::vector<T> const& base) -> bool {
        return std::ranges::equal(
            value, base, [](T const& left, T const& right) { return s7::equivalent(left, right); });
    }
};

template <typename T, std::size_t N>
struct TypeWriter<std::array<T, N>> {
    static auto write(SExprIR& ir, std::array<T, N> const& values) -> Expr {
        auto result{ir.form("list")};
        for (auto const& value : values) {
            result.add(s7::write(ir, value));
        }
        return result.build();
    }
    static auto equivalent(std::array<T, N> const& value, std::array<T, N> const& base) -> bool {
        return std::ranges::equal(
            value, base, [](T const& left, T const& right) { return s7::equivalent(left, right); });
    }
};

template <typename T, std::size_t N>
struct TypeWriter<Vector<T, N>> {
    static auto write(SExprIR& ir, Vector<T, N> const& value) -> Expr {
        auto form{ir.form(std::floating_point<T> ? "float-vector" : "int-vector")};
        for (auto component : value.elements) {
            form.add(s7::write(ir, component));
        }
        return form.build();
    }
};

template <>
struct TypeWriter<Rotator3d> {
    static auto write(SExprIR& ir, Rotator3d const& rotation) -> Expr {
        auto form{ir.form("float-vector")};
        form.add(s7::write(ir, rotation.pitch));
        form.add(s7::write(ir, rotation.yaw));
        form.add(s7::write(ir, rotation.roll));
        return form.build();
    }
};

template <>
struct TypeWriter<Frequency> {
    static auto write(SExprIR& ir, Frequency const value) -> Expr {
        return s7::write(ir, value.hz());
    }
};

template <typename T>
auto serialize(T const& value) -> std::string {
    SExprIR ir;
    auto const expression{write(ir, value)};
    return lispb::SExprRenderer{ir}.render(expression);
}
}
