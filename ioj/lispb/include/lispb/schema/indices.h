#pragma once

#include <lispb/index.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declaration_handle.h>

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
struct ResolvedOccurrences;
struct SoaColumns;

using BitPlacementId = Index<BitPlacement, std::numeric_limits<std::uint32_t>::max()>;
using DeclarationId = Index<DeclarationTag>;
using EnumDomainId = Index<EnumDomains>;
using ResolvedChildId = Index<ResolvedChildren>;
using ResolvedOccurrenceId = Index<ResolvedOccurrences>;
using SoaColumnId = Index<SoaColumns>;

class TypeId {
  public:
    static constexpr auto external_kind{LanguageKeyword::none};
    static_assert(static_cast<std::uint32_t>(external_kind) <= UINT8_MAX);

    constexpr TypeId() = default;
    explicit TypeId(DeclarationHandle source)
        : value_{source.value - 1} {
        assert(source.value && is_schema_declaration(source.kind()));
    }

    auto operator<=>(TypeId const&) const = default;

    [[nodiscard]] static auto external(std::size_t row) -> TypeId {
        assert(row <= DeclarationHandle::index_mask);
        TypeId id;
        id.value_ = (static_cast<std::uint32_t>(external_kind) << DeclarationHandle::kind_shift) |
                    static_cast<std::uint32_t>(row);
        return id;
    }

    [[nodiscard]] constexpr auto kind() const -> LanguageKeyword {
        return static_cast<LanguageKeyword>(value_ >> DeclarationHandle::kind_shift);
    }

    [[nodiscard]] constexpr auto index() const -> std::uint32_t {
        return value_ & DeclarationHandle::index_mask;
    }

    [[nodiscard]] constexpr auto declaration() const -> DeclarationHandle {
        return kind() == external_kind ? DeclarationHandle{} : DeclarationHandle{value_ + 1};
    }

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

[[nodiscard]] constexpr auto is_valid(ResolvedOccurrenceId const id) -> bool {
    return id.value != 0;
}

[[nodiscard]] constexpr auto is_valid(TypeId const id) -> bool {
    return id != TypeId{};
}

}
