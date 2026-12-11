#pragma once

#include <ioj/aggregate_fields.h>
#include <ioj/expected.h>
#include <ioj/s7/field_reader.h>
#include <ioj/s7/record_field.h>
#include <ioj/s7/record_schema.h>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

namespace ioj::s7 {
template <typename T, std::size_t Index>
constexpr auto constructor_field() -> bool {
    if constexpr (requires { TypeReader<T>::required; }) {
        return std::ranges::contains(TypeReader<T>::required, Index);
    }
    return false;
}

template <typename T, typename Visit>
void decode_record(DecodeContext context, Visit visit) {
    using Schema = RecordSchema<T>;
    constexpr auto& names{Schema::field_names};
    constexpr auto count{names.size()};
    constexpr auto included{static_cast<std::size_t>(
        std::ranges::count_if(names, [](std::string_view name) { return !name.empty(); }))};
    auto arguments{record_slots(context.reader, context.node, Schema::tag, context.path, included)};
    if (!arguments) {
        append_errors(context.errors, std::move(arguments.error()));
        return;
    }

    std::size_t argument{};
    static constexpr auto const& [... indices]{field_indices<count>};
    template for (constexpr auto index : {indices...}) {
        if constexpr (!names[index].empty()) {
            auto const path{field_path(context.path, names[index])};
            visit.template operator()<index>(DecodeContext{
                context.reader, (*arguments)[argument++], path, context.mode, context.errors});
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
    template for (constexpr auto index : {indices...}) {
        if constexpr (!Schema::field_names[index].empty()) {
            auto& field{staged...[index]};
            if constexpr (requires {
                              Schema::template Field<index>::set(result, take_field(field));
                          }) {
                if (field) {
                    Schema::template Field<index>::set(result, take_field(field));
                }
            } else if constexpr (!requires { requires Schema::positional; } &&
                                 !constructor_field<T, index>()) {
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
            if constexpr (requires { Schema::template Field<index>::set(value, member); }) {
                if (field.errors.size() == error_count) {
                    Schema::template Field<index>::set(value, member);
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
