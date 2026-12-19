#pragma once

#include <ioj/s7/record_schema.h>

#include <cstddef>
#include <type_traits>

namespace ioj::s7 {
template <std::size_t Index, typename T>
constexpr auto& record_field(T& record) {
    using Schema = RecordSchema<std::remove_const_t<T>>;
    if constexpr (requires { Schema::template get<Index>(record); }) {
        return Schema::template get<Index>(record);
    } else {
        auto& [... fields]{record};
        static_assert(sizeof...(fields) == Schema::field_names.size());
        return fields...[Index];
    }
}
}
