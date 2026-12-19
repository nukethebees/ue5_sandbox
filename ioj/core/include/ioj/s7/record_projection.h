#pragma once

#include <cstddef>

namespace ioj::s7 {
template <std::size_t Index, typename... Fields>
struct ProjectedFieldType;

template <typename... Fields>
struct RecordProjection {
    template <std::size_t Index>
    using Field = typename ProjectedFieldType<Index, Fields...>::type;
};

template <typename IndexEnum>
struct EnumArrayProjection {
    template <std::size_t Index>
    struct Field {
        static constexpr auto& get(auto& value) { return value[static_cast<IndexEnum>(Index)]; }
    };
};

template <auto Member>
struct DirectField {
    static constexpr auto& get(auto& record) { return record.*Member; }
};

template <auto Getter, auto Setter, auto Storage>
struct PackedFieldAccess {
    static constexpr auto get(auto const& record) { return ((record.*Storage).*Getter)(); }
    static constexpr void set(auto& record, bool value) { ((record.*Storage).*Setter)(value); }
};
}
