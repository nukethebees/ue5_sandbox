#pragma once

#include <lispb/bit_layout.h>
#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/facades.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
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

class TypeGraph {
  public:
    TypeGraph() { register_type(LanguageKeyword::bool_); }
    IndexedColumn<SchemaInitializer, TaggedIndex<TypeId, LanguageKeyword::external_type>>
        external_defaults;

    Enums enums;
    EnumArrays enum_arrays;
    Facades facades;
    IntegerScalars integer_scalars;
    Records records;
    Soas soas;
    TaggedUnions tagged_unions;

    auto table(TypeId schema) const -> Table const& { return tables_.at(schema); }

    auto bit_layout(TypeId id) const -> BitLayout const& { return bit_layouts_[index(id)]; }

    auto name(TypeId id) const -> StringId;
    auto types() const -> std::span<TypeId const> { return types_; }
    auto index(TypeId id) const -> std::uint32_t;
    auto slot_count() const -> std::size_t { return names_.size(); }

  private:
    friend struct SchemaAnalyzer;

    auto register_type(LanguageKeyword kind) -> TypeId;
    void finish_registration();

    std::map<TypeId, Table> tables_;
    std::vector<BitLayout> bit_layouts_;

    std::array<std::uint32_t, 256> bases_{};
    std::vector<TypeId> types_;
    std::vector<StringId> names_;
};

}
