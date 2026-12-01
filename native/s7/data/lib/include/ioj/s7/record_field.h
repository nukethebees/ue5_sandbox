#pragma once

#include <ioj/s7/record_projection.h>
#include <ioj/s7/record_schema.h>

#include <cstddef>
#include <type_traits>

namespace ioj::s7 {
template <std::size_t Index, typename... Fields>
struct ProjectedFieldType {
    using type = Fields...[Index];
};

template <std::size_t Index, typename T>
constexpr decltype(auto) record_field(T& record) {
    using Schema = RecordSchema<std::remove_const_t<T>>;
    if constexpr (requires { typename Schema::template field<Index>; }) {
        return Schema::template field<Index>::get(record);
    } else {
        auto& [... fields]{record};
        static_assert(sizeof...(fields) == Schema::field_names.size());
        return (fields...[Index]);
    }
}
}
