#pragma once

#include <ioj/aggregate_fields.h>
#include <ioj/expected.h>
#include <ioj/s7/field_reader.h>
#include <ioj/s7/record_field.h>
#include <ioj/s7/record_schema.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace ioj::s7 {
inline auto named_arguments(DecodeContext context, std::string_view tag)
    -> ReadResult<std::span<NodeIndex const>> {
    auto const& reader{context.reader};
    auto children{reader.list(context.node, context.path)};
    if (!children) {
        return children;
    }

    auto const& ast{reader.ast()};
    if (children->empty() || ast.node(children->front()).kind != NodeKind::Keyword ||
        ast.text(children->front()) != tag) {
        return read_error(
            AstErrorCode::ExpectedRecord, context.path, std::format("Expected a '{}' record", tag));
    }
    return children;
}

inline auto property_index(DecodeContext context,
                           std::span<std::string_view const> names,
                           std::span<NodeIndex const> children,
                           std::size_t i) -> std::optional<std::size_t> {
    auto const& ast{context.reader.ast()};
    auto const key{children[i]};
    if (i + 1 == children.size()) {
        context.errors.push_back({AstErrorCode::MissingValue,
                                  std::format("{}[{}]", context.path, i),
                                  "Property has no value"});
    }
    if (ast.node(key).kind != NodeKind::Keyword) {
        context.errors.push_back({AstErrorCode::ExpectedKeyword,
                                  std::format("{}[{}]", context.path, i),
                                  "Expected a property keyword"});
        return std::nullopt;
    }

    auto const name{ast.text(key)};
    auto const match{std::ranges::find(names, name)};
    if (name.empty() || match == names.end()) {
        context.errors.push_back({AstErrorCode::UnknownProperty,
                                  field_path(context.path, name),
                                  std::format("Unknown property ':{}'", name)});
        return std::nullopt;
    }
    return static_cast<std::size_t>(match - names.begin());
}

template <std::size_t N, typename Visit>
void read_record(DecodeContext context,
                 std::string_view tag,
                 std::array<std::string_view, N> const& names,
                 Visit visit) {
    auto children{named_arguments(context, tag)};
    if (!children) {
        append_errors(context.errors, std::move(children.error()));
        return;
    }

    RecordMask<std::size_t, N> seen;
    auto const count{children->size()};
    for (std::size_t i{1}; i < count; i += 2) {
        auto const field{property_index(context, names, *children, i)};
        if (!field) {
            continue;
        }

        auto const name{names[*field]};
        if (seen.has(*field)) {
            context.errors.push_back({AstErrorCode::DuplicateProperty,
                                      std::format("{}[{}]", context.path, i),
                                      std::format("Duplicate property ':{}'", name)});
            continue;
        }

        seen.set(*field);
        if (i + 1 < count) {
            visit(*field, (*children)[i + 1], field_path(context.path, name));
        }
    }
}

template <typename T>
constexpr auto required_record_fields() {
    constexpr auto count{RecordSchema<T>::field_names.size()};
    if constexpr (requires { TypeReader<T>::required; }) {
        return required_fields<std::size_t, count>(TypeReader<T>::required);
    } else {
        return RecordMask<std::size_t, count>{};
    }
}

template <typename T, typename Visit>
void decode_record(DecodeContext context, Visit visit) {
    using Schema = RecordSchema<T>;
    constexpr auto& names{Schema::field_names};
    constexpr auto count{names.size()};
    if constexpr (requires { requires Schema::positional; }) {
        constexpr auto included{static_cast<std::size_t>(
            std::ranges::count_if(names, [](std::string_view name) { return !name.empty(); }))};
        auto arguments{positional_arguments(
            context.reader, context.node, Schema::tag, context.path, included)};
        if (!arguments) {
            append_errors(context.errors, std::move(arguments.error()));
            return;
        }

        std::size_t argument{};
        static constexpr auto const& [... indices]{field_indices<count>};
        template for (constexpr auto index : {indices...}) {
            if constexpr (!names[index].empty()) {
                auto const path{std::format("{}.{}", context.path, names[index])};
                visit.template operator()<index>(DecodeContext{
                    context.reader, (*arguments)[argument++], path, context.mode, context.errors});
            }
        }
    } else {
        RecordMask<std::size_t, count> seen;
        auto const& ast{context.reader.ast()};
        auto const decode{[&](auto const& self, NodeIndex node) -> void {
            if (context.mode != ReadMode::Snapshot && ast.node(node).kind == NodeKind::List) {
                auto const children{ast.children(node)};
                if (!children.empty() && ast.node(children.front()).kind == NodeKind::Keyword &&
                    ast.text(children.front()) == "merge-settings") {
                    for (auto const layer : children.subspan(1)) {
                        self(self, layer);
                    }
                    return;
                }
            }
            read_record(
                {context.reader, node, context.path, context.mode, context.errors},
                Schema::tag,
                names,
                [&](std::size_t field, NodeIndex value, std::string_view location) {
                    seen.set(field);
                    static constexpr auto const& [... indices]{field_indices<count>};
                    template for (constexpr auto index : {indices...}) {
                        if constexpr (!names[index].empty()) {
                            if (field == index) {
                                visit.template operator()<index>(DecodeContext{
                                    context.reader, value, location, context.mode, context.errors});
                                return;
                            }
                        }
                    }
                });
        }};
        decode(decode, context.node);

        if (context.mode == ReadMode::Snapshot) {
            RecordMask<std::size_t, count> all;
            for (std::size_t i{}; i < count; ++i) {
                if (!names[i].empty()) {
                    all.set(i);
                }
            }
            require_fields<std::size_t>(seen, all, names, context.path, context.errors);
        } else if (context.mode == ReadMode::Create) {
            constexpr auto required{required_record_fields<T>()};
            require_fields<std::size_t>(seen, required, names, context.path, context.errors);
        }
    }
}

template <typename T, typename Make, typename... Fields>
auto read_staged_record(DecodeContext context, Make make, std::optional<Fields>... staged)
    -> ReadResult<T> {
    using Schema = RecordSchema<T>;
    static_assert(sizeof...(Fields) == Schema::field_names.size());
    decode_record<T>(context, [&]<std::size_t index>(DecodeContext field) {
        read_record_field<T, index, true>(field, staged...[index]);
    });
    if (!context.errors.empty()) {
        return err<ReadResult<T>>(std::move(context.errors));
    }

    auto result{make([&]<std::size_t index> { return take_field(staged...[index]); })};
    static constexpr auto const& [... indices]{field_indices<sizeof...(Fields)>};
    constexpr auto required{required_record_fields<T>()};
    template for (constexpr auto index : {indices...}) {
        if constexpr (!Schema::field_names[index].empty()) {
            auto& field{staged...[index]};
            if constexpr (requires {
                              Schema::template field<index>::set(result, take_field(field));
                          }) {
                if (field) {
                    Schema::template field<index>::set(result, take_field(field));
                }
            } else if constexpr (!requires { requires Schema::positional; } &&
                                 !required.has(index)) {
                if (field) {
                    record_field<index>(result) = take_field(field);
                }
            }
        }
    }
    return result;
}

template <typename T, typename Make>
auto construct_record(DecodeContext context, Make make) -> ReadResult<T> {
    static constexpr auto const& [... indices]{field_indices<RecordSchema<T>::field_names.size()>};
    return read_staged_record<T>(
        context,
        make,
        std::optional<
            std::remove_cvref_t<decltype(record_field<indices>(std::declval<T&>()))>>{}...);
}

template <typename T>
struct RecordReader {
    using value_type = T;

    static void decode(DecodeContext context, T& value) {
        using Schema = RecordSchema<T>;
        decode_record<T>(context, [&]<std::size_t index>(DecodeContext field) {
            auto&& member{record_field<index>(value)};
            auto const error_count{field.errors.size()};
            read_record_field<T, index>(field, member);
            if constexpr (requires { Schema::template field<index>::set(value, member); }) {
                if (field.errors.size() == error_count) {
                    Schema::template field<index>::set(value, member);
                }
            }
        });
    }

    static auto read(Reader const& reader, NodeIndex node, std::string_view path) -> ReadResult<T> {
        AstDiagnostics errors;
        DecodeContext const context{reader, node, path, reader.mode(), errors};
        if constexpr (std::default_initializable<T>) {
            T value{};
            decode_field(context, value);
            if (!errors.empty()) {
                return err<ReadResult<T>>(std::move(errors));
            }
            return value;
        } else {
            return TypeReader<T>::construct(context);
        }
    }
};
}
