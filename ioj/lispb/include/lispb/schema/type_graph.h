#pragma once

#include <lispb/error_or.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/bit_layout.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_definitions.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace lispb {
class Declarations;
struct Manifest;
class TypeGraphBuilder;

class TypeGraph {
  public:
    TypeGraph() = default;
    explicit TypeGraph(Declarations const& declarations);
    auto type(TypeRefId reference) const -> TypeId { return targets_[reference]; }
    auto setting(SettingId id) const -> RecordFieldPath { return settings_[id]; }

    auto definitions() const -> TypeDefinitions const& { return definitions_; }
    auto enum_domains() const -> EnumDomains const& { return enum_domains_; }
    auto table(DeclarationHandle schema) const -> Table const& { return tables_.at(schema); }
    auto nested(SoaMemberId member) const -> DeclarationHandle { return nested_.at(member); }

    auto bit_layout(TypeId id) const -> BitLayout const& { return bit_layouts_[index(id)]; }

    auto declarations() const -> Declarations const& { return *declarations_; }
    auto name(TypeId id) const -> StringId;
    auto types() const -> std::span<TypeId const> { return types_; }
    auto index(TypeId id) const -> std::uint32_t;
    auto slot_count() const -> std::size_t { return names_.size(); }

  private:
    friend TypeGraphBuilder;

    TypeDefinitions definitions_;
    EnumDomains enum_domains_;
    IndexedColumn<TypeId, OneBasedIndex<TypeRefId>> targets_;
    IndexedColumn<RecordFieldPath, OneBasedIndex<SettingId>> settings_;
    std::map<DeclarationHandle, Table> tables_;
    std::map<SoaMemberId, DeclarationHandle> nested_;
    std::vector<BitLayout> bit_layouts_;

    Declarations const* declarations_{};

    std::array<std::uint32_t, 256> bases_{};
    std::vector<TypeId> types_;
    std::vector<StringId> names_;
};

auto resolve_type_graph(Diagnostics& diagnostics, lispb::Manifest const& manifest)
    -> ErrorOr<TypeGraph>;
}
