#pragma once

#include <ioj/aggregate_fields.h>
#include <ioj/expected.h>
#include <ioj/s7/field_reader.h>
#include <ioj/s7/record_field.h>
#include <ioj/s7/record_schema.h>

#include <concepts>
#include <cstddef>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

namespace ioj::s7 {
template <typename T, typename Visit>
void decode_record(DecodeContext context, Visit visit) {
    using Schema = RecordSchema<T>;
    constexpr auto& names{Schema::field_names};
    auto arguments{
        record_slots(context.reader, context.node, Schema::tag, context.path, names.size())};
    if (!arguments) {
        append_errors(context.errors, std::move(arguments.error()));
        return;
    }

    static constexpr auto const& [... indices]{field_indices<names.size()>};
    template for (constexpr auto index : {indices...}) {

        auto const path{field_path(context.path, names[index])};
        visit.template operator()<index>(
            DecodeContext{context.reader, (*arguments)[index], path, context.mode, context.errors});
    }
}

template <typename T, typename... Fields>
auto read_staged_record(DecodeContext context, std::optional<Fields>... staged) -> ReadResult<T> {
    static_assert(sizeof...(Fields) == RecordSchema<T>::field_names.size());
    decode_record<T>(context, [&]<std::size_t index>(DecodeContext field) {
        read_record_field<T, index, true>(field, staged...[index]);
    });
    if (!context.errors.empty()) {
        return err<ReadResult<T>>(std::move(context.errors));
    }

    return T{take_field(staged)...};
}

template <typename T>
auto construct_record(DecodeContext context) -> ReadResult<T> {
    static constexpr auto const& [... indices]{field_indices<RecordSchema<T>::field_names.size()>};
    return read_staged_record<T>(
        context,
        std::optional<
            std::remove_cvref_t<decltype(record_field<indices>(std::declval<T&>()))>>{}...);
}

template <typename T>
struct RecordReader {
    static void decode(DecodeContext context, T& value) {
        decode_record<T>(context, [&]<std::size_t index>(DecodeContext field) {
            read_record_field<T, index>(field, record_field<index>(value));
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
            return construct_record<T>(context);
        }
    }
};

template <Record T>
struct TypeReader<T> : RecordReader<T> {};
}
