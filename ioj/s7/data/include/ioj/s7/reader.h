#pragma once

#include <ioj/ascii.h>
#include <ioj/constrained_value.h>
#include <ioj/enum_traits.h>
#include <ioj/require.h>
#include <ioj/rotator_types.h>
#include <ioj/s7/ast.h>
#include <ioj/s7/decode_context.h>
#include <ioj/s7/read_mode.h>
#include <ioj/s7/record_schema.h>
#include <ioj/try_numeric_cast.h>
#include <ioj/vector.h>
#include <ioj/virtual_array.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj::s7 {
[[nodiscard]] auto read_list(Ast const& ast, NodeIndex node) -> std::span<NodeIndex const>;
[[nodiscard]] auto read_symbol(Ast const& ast, NodeIndex node) -> std::string_view;
[[nodiscard]] auto read_number(Ast const& ast, NodeIndex node) -> double;

template <typename T>
void decode_field(DecodeContext context, T& destination, auto&... args);

template <typename T>
concept Readable = requires(Ast const& ast, NodeIndex node, ReadMode mode) {
    { TypeReader<T>::read(ast, node, mode) } -> std::same_as<T>;
};

template <typename T>
[[nodiscard]] auto
    read(Ast const& ast, NodeIndex const node, ReadMode mode = ReadMode::Create, auto&... args)
        -> T {
    if constexpr (requires { TypeReader<T>::read(ast, node, mode, args...); }) {
        return TypeReader<T>::read(ast, node, mode, args...);
    } else {
        static_assert(Readable<T>, "Missing S7 reader or required reader arguments");
        return TypeReader<T>::read(ast, node, mode);
    }
}

template <std::integral T>
    requires (!std::same_as<T, bool>)
struct TypeReader<T> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode mode) -> T {

        auto const kind{ast.node(node).kind};
        if (kind == NodeKind::Integer || kind == NodeKind::Ratio) {
            auto value{std::int64_t{}};
            if (kind == NodeKind::Ratio) {
                auto const ratio{ast.ratio(node)};
                require(ratio.denominator > 0 && ratio.numerator % ratio.denominator == 0,
                        "Expected an exact integer");
                value = ratio.numerator / ratio.denominator;
            } else {
                value = ast.integer(node);
            }
            auto converted{try_numeric_cast<T>(value)};
            require(converted.has_value(), "Integer outside destination range");
            return *converted;
        }
        require(kind == NodeKind::Real && mode != ReadMode::Snapshot, "Expected an integer");
        auto converted{try_numeric_cast<T>(ast.real(node))};
        require(converted.has_value(), "Expected an integer within the destination range");
        return *converted;
    }
};

template <std::floating_point T>
struct TypeReader<T> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode) -> T {
        auto converted{try_numeric_cast<T>(read_number(ast, node))};
        require(converted.has_value(), "Number outside destination range");
        return *converted;
    }
};

template <typename T>
    requires requires(typename T::value_type value, T const object) {
        requires std::integral<typename T::value_type>;
        { T::is_valid_value(value) } -> std::same_as<bool>;
        { object.value() } -> std::same_as<typename T::value_type>;
        object.raw_value();
    }
struct TypeReader<T> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode mode) -> T {
        auto value{s7::read<typename T::value_type>(ast, node, mode)};
        require(T::is_valid_value(value), "Integer is outside the scalar domain");
        return T{value};
    }
};

template <>
struct TypeReader<bool> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode) -> bool {
        require(ast.node(node).kind == NodeKind::Boolean, "Expected a boolean");
        return ast.boolean(node);
    }
};

template <typename T>
concept SerializedEnum = std::is_enum_v<T> && requires(T value) {
    EnumTraits<T>::values;
    { to_serialized_string(value) } -> std::convertible_to<std::string_view>;
};

template <SerializedEnum T>
struct TypeReader<T> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode) -> T {
        auto name{read_symbol(ast, node)};
        auto const& values{EnumTraits<T>::values};
        auto const found{std::ranges::find_if(values, [&](T value) {
            return equals_ignore_case(to_serialized_string(value), name);
        })};
        require(found != std::end(values), "Unknown enum value");
        return *found;
    }
};

template <typename T, ConstrainedValuePolicy Policy>
struct TypeReader<ConstrainedValue<T, Policy>> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode mode)
        -> ConstrainedValue<T, Policy> {
        return ConstrainedValue<T, Policy>::make(s7::read<T>(ast, node, mode));
    }
};

template <typename T, typename Storage = std::vector<T>, typename ReadElement>
auto read_vector(Ast const& ast, NodeIndex node, ReadMode mode, ReadElement read_element)
    -> Storage {
    auto children{read_list(ast, node)};
    Storage result;
    auto const count{children.size()};
    require(count <= result.max_size(), "Too many list elements");
    result.reserve(static_cast<typename Storage::size_type>(count));
    for (auto child : children) {
        result.push_back(read_element(ast, child, mode));
    }
    return result;
}

template <typename T>
struct TypeReader<std::vector<T>> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode mode) -> std::vector<T> {
        return read_vector<T>(
            ast, node, mode, [](Ast const& source, NodeIndex child, ReadMode child_mode) {
                return s7::read<T>(source, child, child_mode);
            });
    }
};

template <typename T>
struct TypeReader<VirtualArray<T>> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode mode, auto&... args)
        -> VirtualArray<T> {
        return read_vector<T, VirtualArray<T>>(
            ast, node, mode, [&](Ast const& source, NodeIndex child, ReadMode child_mode) {
                return s7::read<T>(source, child, child_mode, args...);
            });
    }
};

template <typename T, std::size_t N>
struct TypeReader<std::array<T, N>> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode mode) -> std::array<T, N> {
        auto children{read_list(ast, node)};
        return elements(ast, children, mode);
    }
    static auto elements(Ast const& ast, std::span<NodeIndex const> children, ReadMode mode)
        -> std::array<T, N> {
        require(children.size() == N, "Unexpected array size");
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return std::array<T, N>{s7::read<T>(ast, children[I], mode)...};
        }(std::make_index_sequence<N>{});
    }
};

template <typename T>
struct TypeReader<std::optional<T>> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode mode, auto&... args)
        -> std::optional<T> {
        if (ast.node(node).kind == NodeKind::Keyword && ast.text(node) == "none") {
            return std::nullopt;
        }
        return std::optional<T>{std::in_place, s7::read<T>(ast, node, mode, args...)};
    }
};

template <typename T, std::size_t N>
struct TypeReader<Vector<T, N>> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode mode) -> Vector<T, N> {
        require(ast.node(node).kind == NodeKind::Vector, "Expected a numeric vector");
        return Vector<T, N>{TypeReader<std::array<T, N>>::elements(ast, ast.children(node), mode)};
    }
};

template <>
struct TypeReader<Rotator3d> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode mode) -> Rotator3d {
        require(ast.node(node).kind == NodeKind::Vector,
                "Expected a numeric vector with 3 components");
        auto const angles{
            TypeReader<std::array<double, 3>>::elements(ast, ast.children(node), mode)};
        return Rotator3d{angles[0], angles[1], angles[2]};
    }
};

template <typename T>
void decode_field(DecodeContext context, T& destination, auto&... args) {
    if constexpr (requires { TypeReader<T>::decode(context, destination, args...); }) {
        TypeReader<T>::decode(context, destination, args...);
    } else if constexpr (requires { TypeReader<T>::decode(context, destination); }) {
        TypeReader<T>::decode(context, destination);
    } else {
        destination = read<T>(context.ast, context.node, context.mode, args...);
    }
}

inline auto tagged_record(Ast const& ast, NodeIndex node) -> std::span<NodeIndex const> {

    require(ast.node(node).kind == NodeKind::Vector, "Expected a record vector");
    auto const slots{ast.children(node)};
    require(!slots.empty() && ast.node(slots.front()).kind == NodeKind::Keyword,
            "Expected a tagged record");
    return slots;
}

inline auto record_slots(Ast const& ast, NodeIndex node, std::string_view tag, std::size_t count)
    -> std::span<NodeIndex const> {
    auto values{tagged_record(ast, node)};
    require(ast.text(values.front()) == tag, "Unexpected record type");
    require(values.size() == count + 1, "Unexpected record arity");
    return values.subspan(1);
}

}
