#pragma once

#include <lispb/facades.h>
#include <lispb/functions.h>
#include <lispb/indexed_column.h>
#include <lispb/parameters.h>
#include <lispb/record_fields.h>
#include <lispb/record_semantics.h>
#include <lispb/schema_indices.h>
#include <lispb/semantic_indices.h>
#include <lispb/setting_categories.h>
#include <lispb/setting_controls.h>
#include <lispb/settings.h>
#include <lispb/soa_semantics.h>

namespace lispb {

struct SettingPath : RecordFieldPath {
    TypeId owner;
};

class SemanticModel {
  public:
    Facades facades;
    Functions functions;
    Parameters parameters;
    RecordSemantics records;
    SoaSemantics soas;

    SettingCategories setting_categories;
    SettingControls setting_controls;
    Settings settings;

    auto setting(SettingId id) const -> SettingPath { return settings_[id]; }

  private:
    friend struct SchemaAnalyzer;

    void register_type(TypeId type);

    IndexedColumn<SettingPath, OneBasedIndex<SettingId>> settings_;
};

}
