#pragma once

#include <ioj/ascii.h>
#include <ioj/constrained_value.h>
#include <ioj/enum_traits.h>
#include <ioj/expected.h>
#include <ioj/rotator_types.h>
#include <ioj/s7/ast_result.h>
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
#include <expected>
#include <format>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj::s7 {
inline auto field_path(std::string_view path, std::string_view name) -> std::string {
    return path.empty() ? std::string{name} : std::format("{}.{}", path, name);
}

[[nodiscard]] inline auto read_error(AstErrorCode const code,
                                     std::string_view const path,
                                     std::string message) -> std::unexpected<AstDiagnostics> {
    return std::unexpected<AstDiagnostics>{
        std::in_place,
        std::initializer_list<AstDiagnostic>{{code, std::string{path}, std::move(message)}}};
}

inline void append_errors(AstDiagnostics& destination, AstDiagnostics source) {
    destination.insert(destination.end(),
                       std::make_move_iterator(source.begin()),
                       std::make_move_iterator(source.end()));
}

[[nodiscard]] auto read_list(Ast const& ast, NodeIndex node, std::string_view path)
    -> ReadResult<std::span<NodeIndex const>>;
[[nodiscard]] auto read_symbol(Ast const& ast, NodeIndex node, std::string_view path)
    -> ReadResult<std::string>;
[[nodiscard]] auto read_number(Ast const& ast, NodeIndex node, std::string_view path)
    -> ReadResult<double>;

template <typename T>
void decode_field(DecodeContext context, T& destination);

template <typename T>
concept Readable = requires(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode) {
    { TypeReader<T>::read(ast, node, path, mode) } -> std::same_as<ReadResult<T>>;
};

template <typename T>
[[nodiscard]] auto read(Ast const& ast,
                        NodeIndex const node,
                        std::string_view const path,
                        ReadMode mode = ReadMode::Create) -> ReadResult<T> {
    static_assert(Readable<T>,
                  "Missing or incomplete S7 TypeReader specialization for this destination type");
    if constexpr (Readable<T>) {
        return TypeReader<T>::read(ast, node, path, mode);
    }
}

template <std::integral T>
    requires (!std::same_as<T, bool>)
struct TypeReader<T> {
    static auto
        read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode mode)
            -> ReadResult<T> {

        auto const kind{ast.node(node).kind};
        if (kind == NodeKind::Integer || kind == NodeKind::Ratio) {
            auto value{std::int64_t{}};
            if (kind == NodeKind::Ratio) {
                auto const ratio{ast.ratio(node)};
                if (ratio.denominator <= 0 || ratio.numerator % ratio.denominator != 0) {
                    return read_error(
                        AstErrorCode::InvalidNumber, path, "Expected an exact integer");
                }
                value = ratio.numerator / ratio.denominator;
            } else {
                value = ast.integer(node);
            }
            if (auto const converted{try_numeric_cast<T>(value)}) {
                return *converted;
            }
        } else if (kind == NodeKind::Real && mode != ReadMode::Snapshot) {
            if (auto const converted{try_numeric_cast<T>(ast.real(node))}) {
                return *converted;
            }
        }
        return read_error(
            AstErrorCode::InvalidNumber, path, "Expected an integer within the destination range");
    }
};

template <std::floating_point T>
struct TypeReader<T> {
    static auto read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode)
        -> ReadResult<T> {
        auto value{read_number(ast, node, path)};
        if (!value) {
            return err<ReadResult<T>>(std::move(value.error()));
        }
        if (auto const converted{try_numeric_cast<T>(*value)}) {
            return *converted;
        }
        return read_error(
            AstErrorCode::InvalidNumber, path, "Number is outside the destination range");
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
    static auto
        read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode mode)
            -> ReadResult<T> {
        auto value{s7::read<typename T::value_type>(ast, node, path, mode)};
        if (!value) {
            return err<ReadResult<T>>(std::move(value.error()));
        }
        if (!T::is_valid_value(*value)) {
            return read_error(
                AstErrorCode::InvalidNumber, path, "Integer is outside the scalar domain");
        }
        return ok<ReadResult<T>>(*value);
    }
};

template <>
struct TypeReader<bool> {
    static auto read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode)
        -> ReadResult<bool> {
        if (ast.node(node).kind != NodeKind::Boolean) {
            return read_error(AstErrorCode::InvalidType, path, "Expected a boolean");
        }
        return ast.boolean(node);
    }
};

template <>
struct TypeReader<std::string> {
    static auto read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode)
        -> ReadResult<std::string> {
        if (ast.node(node).kind != NodeKind::String) {
            return read_error(AstErrorCode::InvalidType, path, "Expected a string");
        }
        return ok<ReadResult<std::string>>(ast.text(node));
    }
};

template <typename T>
concept SerializedEnum = std::is_enum_v<T> && requires(T value) {
    EnumTraits<T>::values;
    { to_serialized_string(value) } -> std::convertible_to<std::string_view>;
};

template <SerializedEnum T>
struct TypeReader<T> {
    static auto read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode)
        -> ReadResult<T> {
        auto name{read_symbol(ast, node, path)};
        if (!name) {
            return err<ReadResult<T>>(std::move(name.error()));
        }
        for (auto const value : EnumTraits<T>::values) {
            if (equals_ignore_case(to_serialized_string(value), *name)) {
                return value;
            }
        }
        return read_error(
            AstErrorCode::UnknownSymbol, path, std::format("Unknown enum value '{}'", *name));
    }
};

template <typename T, ConstrainedValuePolicy Policy>
struct TypeReader<ConstrainedValue<T, Policy>> {
    static auto
        read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode mode)
            -> ReadResult<ConstrainedValue<T, Policy>> {
        auto value{s7::read<T>(ast, node, path, mode)};
        if (!value) {
            return err<ReadResult<ConstrainedValue<T, Policy>>>(std::move(value.error()));
        }
        auto constrained{ConstrainedValue<T, Policy>::try_make(std::move(*value))};
        if (!constrained) {
            return read_error(std::is_arithmetic_v<T> ? AstErrorCode::InvalidNumber
                                                      : AstErrorCode::InvalidType,
                              path,
                              Policy.message);
        }
        return std::move(*constrained);
    }
};

template <typename T, typename Storage = std::vector<T>, typename ReadElement>
auto read_vector(
    Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode, ReadElement read_element)
    -> ReadResult<Storage> {
    auto children{read_list(ast, node, path)};
    if (!children) {
        return err<ReadResult<Storage>>(std::move(children.error()));
    }
    Storage result;
    AstDiagnostics errors;
    auto const count{children->size()};
    if (count > result.max_size()) {
        return read_error(AstErrorCode::LimitExceeded, path, "Too many list elements");
    }
    result.reserve(static_cast<typename Storage::size_type>(count));
    for (std::size_t i{}; i < count; ++i) {
        auto value{read_element(ast, (*children)[i], std::format("{}[{}]", path, i), mode)};
        if (value) {
            result.push_back(std::move(*value));
        } else {
            append_errors(errors, std::move(value.error()));
        }
    }
    if (!errors.empty()) {
        return err<ReadResult<Storage>>(std::move(errors));
    }
    return result;
}

template <typename T>
struct TypeReader<std::vector<T>> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<std::vector<T>> {
        return read_vector<T>(ast, node, path, mode, s7::read<T>);
    }
};

template <typename T>
struct TypeReader<VirtualArray<T>> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<VirtualArray<T>> {
        return read_vector<T, VirtualArray<T>>(ast, node, path, mode, s7::read<T>);
    }
};

template <typename T, std::size_t N>
struct TypeReader<std::array<T, N>> {
    static auto
        read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode mode)
            -> ReadResult<std::array<T, N>> {
        auto children{read_list(ast, node, path)};
        if (!children) {
            return err<ReadResult<std::array<T, N>>>(std::move(children.error()));
        }
        return elements(ast, *children, path, mode);
    }
    static auto elements(Ast const& ast,
                         std::span<NodeIndex const> children,
                         std::string_view path,
                         ReadMode mode) -> ReadResult<std::array<T, N>> {
        if (children.size() != N) {
            return read_error(
                AstErrorCode::InvalidType, path, std::format("Expected {} elements", N));
        }
        std::array<std::optional<T>, N> values;
        AstDiagnostics errors;
        for (std::size_t i{}; i < N; ++i) {
            auto value{s7::read<T>(ast, children[i], std::format("{}[{}]", path, i), mode)};
            if (value) {
                values[i] = std::move(*value);
            } else {
                append_errors(errors, std::move(value.error()));
            }
        }
        if (!errors.empty()) {
            return err<ReadResult<std::array<T, N>>>(std::move(errors));
        }
        auto& [... elements]{values};
        return std::array<T, N>{std::move(*elements)...};
    }
};

template <typename T>
struct TypeReader<std::optional<T>> {
    static auto
        read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode mode)
            -> ReadResult<std::optional<T>> {
        if (ast.node(node).kind == NodeKind::Keyword && ast.text(node) == "none") {
            return ok<ReadResult<std::optional<T>>>();
        }
        auto value{s7::read<T>(ast, node, path, mode)};
        if (!value) {
            return err<ReadResult<std::optional<T>>>(std::move(value.error()));
        }
        return ok<ReadResult<std::optional<T>>>(std::move(*value));
    }
};

template <typename T, std::size_t N>
struct TypeReader<Vector<T, N>> {
    static auto
        read(Ast const& ast, NodeIndex const node, std::string_view const path, ReadMode mode)
            -> ReadResult<Vector<T, N>> {
        if (ast.node(node).kind != NodeKind::Vector) {
            return read_error(AstErrorCode::InvalidType,
                              path,
                              std::format("Expected a numeric vector with {} components", N));
        }
        return TypeReader<std::array<T, N>>::elements(ast, ast.children(node), path, mode)
            .transform([](auto values) { return Vector<T, N>{values}; });
    }
};

template <>
struct TypeReader<Rotator3d> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<Rotator3d> {
        if (ast.node(node).kind != NodeKind::Vector) {
            return read_error(
                AstErrorCode::InvalidType, path, "Expected a numeric vector with 3 components");
        }
        return TypeReader<std::array<double, 3>>::elements(ast, ast.children(node), path, mode)
            .transform(
                [](auto const& angles) { return Rotator3d{angles[0], angles[1], angles[2]}; });
    }
};

template <typename T>
void read_field(DecodeContext context, std::optional<T>& destination) {
    auto value{read<T>(context.ast, context.node, context.path, context.mode)};
    if (value) {
        destination.emplace(std::move(*value));
    } else {
        append_errors(context.errors, std::move(value.error()));
    }
}

template <typename T>
void decode_field(DecodeContext context, T& destination) {
    if constexpr (requires { TypeReader<T>::decode(context, destination); }) {
        TypeReader<T>::decode(context, destination);
    } else {
        auto value{read<T>(context.ast, context.node, context.path, context.mode)};
        if (value) {
            destination = std::move(*value);
        } else {
            append_errors(context.errors, std::move(value.error()));
        }
    }
}

inline auto tagged_record(Ast const& ast, NodeIndex node, std::string_view path)
    -> ReadResult<std::span<NodeIndex const>> {

    if (ast.node(node).kind == NodeKind::Vector) {
        auto const slots{ast.children(node)};
        if (!slots.empty() && ast.node(slots.front()).kind == NodeKind::Keyword) {
            return slots;
        }
    }
    return read_error(AstErrorCode::ExpectedRecord, path, "Expected a tagged record vector");
}

inline auto record_slots(Ast const& ast,
                         NodeIndex node,
                         std::string_view tag,
                         std::string_view path,
                         std::size_t count) -> ReadResult<std::span<NodeIndex const>> {
    auto values{tagged_record(ast, node, path)};
    if (!values) {
        return values;
    }

    if (ast.text(values->front()) != tag) {
        return read_error(AstErrorCode::ExpectedRecord, path, std::format("Expected '{}'", tag));
    }
    if (values->size() != count + 1) {
        return read_error(
            AstErrorCode::InvalidType, path, std::format("'{}' requires {} arguments", tag, count));
    }
    return values->subspan(1);
}

}
