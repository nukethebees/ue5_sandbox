#pragma once

#include <lispb/index.h>
#include <lispb/language_keyword.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace lispb {

struct BitPlacement;
struct DeclarationTag;
class TypeGraph;
struct EnumDomains;
struct ResolvedChildren;
struct SoaColumns;

using BitPlacementId = Index<BitPlacement, std::numeric_limits<std::uint32_t>::max()>;
using DeclarationId = Index<DeclarationTag>;
using EnumDomainId = Index<EnumDomains>;
using ResolvedChildId = Index<ResolvedChildren>;
using SoaColumnId = Index<SoaColumns>;

class TypeId {
  public:
    static constexpr std::uint32_t index_mask{0x00ffffffu};
    static constexpr std::uint32_t kind_shift{24};
    static_assert(static_cast<std::uint32_t>(
                      std::ranges::max(language_keyword_schema_declaration_values)) <= UINT8_MAX);
    static_assert(static_cast<std::uint32_t>(LanguageKeyword::bool_) <= UINT8_MAX);

    constexpr TypeId() = default;
    constexpr TypeId(LanguageKeyword kind, std::uint32_t row)
        : value_{(static_cast<std::uint32_t>(kind) << kind_shift) | row} {
        assert(row <= index_mask);
        assert(kind == LanguageKeyword::bool_ || is_schema_declaration(kind));
    }

    auto operator<=>(TypeId const&) const = default;

    [[nodiscard]] static auto boolean() -> TypeId { return {LanguageKeyword::bool_, 0}; }

    [[nodiscard]] constexpr auto kind() const -> LanguageKeyword {
        return static_cast<LanguageKeyword>(value_ >> kind_shift);
    }

    [[nodiscard]] constexpr auto index() const -> std::uint32_t { return value_ & index_mask; }


  private:
    std::uint32_t value_{UINT32_MAX};
};
static_assert(sizeof(TypeId) == 4);

[[nodiscard]] constexpr auto is_valid(BitPlacementId const id) -> bool {
    return id != BitPlacementId{};
}

[[nodiscard]] constexpr auto is_valid(DeclarationId const id) -> bool {
    return id.value != 0;
}

[[nodiscard]] constexpr auto is_valid(TypeId const id) -> bool {
    return id != TypeId{};
}

}
