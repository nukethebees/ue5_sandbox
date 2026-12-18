#pragma once

#include <lispb/child_occurrences.h>
#include <lispb/declaration_indices.h>
#include <lispb/enumerators.h>
#include <lispb/functions.h>
#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_named_codes.h>
#include <lispb/parameters.h>
#include <lispb/record_fields.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/semantic_relations.h>
#include <lispb/setting_categories.h>
#include <lispb/setting_controls.h>
#include <lispb/settings.h>
#include <lispb/soa_columns.h>
#include <lispb/soa_mask_dimensions.h>

namespace lispb {

struct SettingPath : RecordFieldPath {
    TypeId owner;
};

class SemanticModel {
  public:
    InitializerValues initializers;
    ChildOccurrences children;
    Enumerators enumerators;
    Functions functions;
    PackedNamedCodes packed_named_codes;
    Parameters parameters;
    SemanticRelations semantic_relations;

    SettingCategories setting_categories;
    SettingControls setting_controls;
    Settings settings;

    SoaMaskDimensions soa_mask_dimensions;
    SoaColumns soa_columns;

    auto setting(SettingId id) const -> SettingPath { return settings_[id]; }

    auto nested(SoaColumnId member) const -> TypeId {
        auto const ref{soa_columns.type[member]};
        auto const id{ref.type};
        return id.kind() == LanguageKeyword::table && ref.plain() ? id : TypeId{};
    }

  private:
    friend struct SchemaAnalyzer;

    IndexedColumn<SettingPath, OneBasedIndex<SettingId>> settings_;
};

}
