#pragma once

#include <array>
#include <cstddef>

namespace ioj {
template <std::size_t Count>
inline constexpr auto field_indices{[] {
    std::array<std::size_t, Count> indices{};
    for (std::size_t i{}; i < Count; ++i) {
        indices[i] = i;
    }
    return indices;
}()};

template <std::size_t Index>
constexpr decltype(auto) aggregate_field(auto& record) {
    auto& [... fields]{record};
    return (fields...[Index]);
}

template <typename Visit>
constexpr void for_each_aggregate_field(auto& record, Visit&& visit) {
    auto& [... fields]{record};
    static constexpr auto const& [... indices]{field_indices<sizeof...(fields)>};
    template for (constexpr auto index : {indices...}) {
        visit.template operator()<index>(fields...[index]);
    }
}
}
