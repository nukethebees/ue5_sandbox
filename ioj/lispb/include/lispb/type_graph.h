#pragma once

#include <lispb/bit_layout.h>
#include <lispb/child_occurrences.h>
#include <lispb/declaration_indices.h>
#include <lispb/enum_arrays.h>
#include <lispb/enumerators.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/facades.h>
#include <lispb/functions.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_named_codes.h>
#include <lispb/parameters.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_relations.h>
#include <lispb/setting_categories.h>
#include <lispb/setting_controls.h>
#include <lispb/settings.h>
#include <lispb/soa_columns.h>
#include <lispb/soa_mask_dimensions.h>
#include <lispb/soa_types.h>
#include <lispb/soas.h>
#include <lispb/tagged_unions.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace lispb {

struct SettingPath : RecordFieldPath {
    TypeId owner;
};

class TypeGraph {
  public:
    TypeGraph() { register_type(LanguageKeyword::bool_); }
    std::map<TypeId, SchemaInitializer> external_defaults;
    std::map<TypeId, LanguageKeyword> float_formats;

    InitializerValues initializers;
    ChildOccurrences children;
    Enumerators enumerators;
    Enums enums;
    EnumArrays enum_arrays;
    Facades facades;
    Functions functions;
    IntegerScalars integer_scalars;
    PackedNamedCodes packed_named_codes;
    Parameters parameters;
    Records records;
    SemanticRelations semantic_relations;

    SettingCategories setting_categories;
    SettingControls setting_controls;
    Settings settings;

    SoaMaskDimensions soa_mask_dimensions;
    SoaColumns soa_columns;
    Soas soas;
    TaggedUnions tagged_unions;

    auto setting(SettingId id) const -> SettingPath { return settings_[id]; }

    auto table(TypeId schema) const -> Table const& { return tables_.at(schema); }
    auto nested(SoaColumnId member) const -> TypeId {
        auto const ref{soa_columns.type[member]};
        auto const id{ref.type};
        return id.kind() == LanguageKeyword::table && ref.plain() ? id : TypeId{};
    }

    auto bit_layout(TypeId id) const -> BitLayout const& { return bit_layouts_[index(id)]; }

    auto name(TypeId id) const -> StringId;
    auto types() const -> std::span<TypeId const> { return types_; }
    auto index(TypeId id) const -> std::uint32_t;
    auto slot_count() const -> std::size_t { return names_.size(); }

  private:
    friend struct SchemaAnalyzer;

    auto register_type(LanguageKeyword kind) -> TypeId;
    void finish_registration();

    IndexedColumn<SettingPath, OneBasedIndex<SettingId>> settings_;
    std::map<TypeId, Table> tables_;
    std::vector<BitLayout> bit_layouts_;

    std::array<std::uint32_t, 256> bases_{};
    std::vector<TypeId> types_;
    std::vector<StringId> names_;
};

}
