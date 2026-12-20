#pragma once

#include <ioj/enum_traits.h>

#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/soas.h>
#include <lispb/tagged_unions.h>
#include <lispb/type_id.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace lispb {

using TypeBitWidth = std::uint16_t;

class TypeGraph {
  public:
    TypeGraph() {
        register_type(TypeKind::Boolean);
        register_type(TypeKind::Macro);
        register_type(TypeKind::ExportCpp);
        register_type(TypeKind::ExportS7);
    }

    Enums enums;
    EnumArrays enum_arrays;
    IntegerScalars integer_scalars;
    std::vector<LanguageKeyword> float_formats;
    Records records;
    Soas soas;
    TaggedUnions tagged_unions;

    auto bit_width(TypeId id) const -> TypeBitWidth { return bit_widths_[index(id)]; }

    auto name(TypeId id) const -> StringId;
    auto types() const -> std::span<TypeId const> { return types_; }
    auto index(TypeId id) const -> std::uint32_t;
    auto slot_count() const -> std::size_t { return names_.size(); }

  private:
    friend struct SemanticAnalyzer;

    auto register_type(TypeKind kind) -> TypeId;
    void finish_registration();

    std::vector<TypeBitWidth> bit_widths_;

    std::array<std::uint32_t, ioj::enum_count<TypeKind>()> bases_{};
    std::vector<TypeId> types_;
    std::vector<StringId> names_;
};

}
