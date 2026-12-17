#include <lispb/schema/tagged_union_types.h>

namespace lispb {

void TaggedUnionTypes::set_cases(TypeId id, std::span<ResolvedCase const> values) {
    cases[id] = {static_cast<std::uint32_t>(case_values.size()),
                 static_cast<std::uint32_t>(values.size())};
    case_values.insert(case_values.end(), values.begin(), values.end());
}

auto TaggedUnionTypes::cases_of(TypeId const id) const -> std::span<ResolvedCase const> {
    auto const range{cases[id]};
    return std::span{case_values}.subspan(range.begin, range.count);
}

} // namespace lispb
