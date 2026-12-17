#include <lispb/schema/soa_columns.h>

#include <cassert>

namespace lispb::schema {

auto SoaColumns::append() -> SoaColumnId {
    auto const row{static_cast<std::uint32_t>(semantic_type.size())};
    semantic_type.push_back({});
    relationship.push_back({});

    return SoaColumnId{row};
}

} // namespace lispb::schema
