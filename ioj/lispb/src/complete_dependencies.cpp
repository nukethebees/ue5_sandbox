#include <lispb/complete_dependencies.h>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <span>

namespace lispb::detail {

auto TypeDependencies::of(schema::TypeId type) const -> std::span<schema::TypeId const> {
    return std::span{targets}.subspan(offsets[type.value],
                                      offsets[type.value + 1] - offsets[type.value]);
}

auto dependency_ranges(std::size_t count, std::vector<TypeDependencyEdge> edges, bool unique)
    -> TypeDependencies {
    std::ranges::stable_sort(edges, {}, &TypeDependencyEdge::owner);
    TypeDependencies result;
    result.offsets.reserve(count + 1);
    result.targets.reserve(edges.size());
    std::size_t position{};

    for (std::uint32_t index{}; index < count; ++index) {
        result.offsets.push_back(static_cast<std::uint32_t>(result.targets.size()));

        while (position < edges.size() && edges[position].owner.value == index) {
            auto const target{edges[position++].target};
            if (!unique || !std::ranges::contains(
                               std::span{result.targets}.subspan(result.offsets.back()), target)) {
                result.targets.push_back(target);
            }
        }
    }

    result.offsets.push_back(static_cast<std::uint32_t>(result.targets.size()));
    return result;
}

}
