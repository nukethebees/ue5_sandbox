#pragma once

#include <ioj/enum_array.h>

#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/records.h>
#include <lispb/soas.h>
#include <lispb/tagged_unions.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace lispb {

using TypeBitWidth = std::uint16_t;

auto metadata_row(TypeId id) -> std::uint32_t;

class TypeGraph {
  public:
    TypeGraph() {
        register_type(TypeKind::Boolean);
        register_type(TypeKind::Macro);
        register_type(TypeKind::ExportCpp);
        register_type(TypeKind::ExportS7);
    }

    auto register_type(TypeKind kind) -> TypeId;
    void register_tag();
    void set_name(TypeId id, StringId name);

    auto bit_width(TypeId id) const -> TypeBitWidth;
    auto is_signed_integer(TypeId id) const -> bool;
    auto floating_point_format(TypeId id) const -> FloatingPointFormat;
    auto name(TypeId id) const -> StringId;
    auto types() const -> std::span<TypeId const> { return types_; }
    auto count(TypeKind kind) const -> std::size_t { return names_[kind].size(); }

    auto enums() const -> Enums const& { return enums_; }
    auto enum_arrays() const -> EnumArrays const& { return enum_arrays_; }
    auto integer_scalars() const -> IntegerScalars const& { return integer_scalars_; }
    auto records() const -> Records const& { return records_; }
    auto soas() const -> Soas const& { return soas_; }
    auto tagged_unions() const -> TaggedUnions const& { return tagged_unions_; }

  private:
    friend struct SemanticAnalyzer;

    static auto declaration_id(TypeKind kind, TypeLocalIdx index) -> TypeId;
    auto integer_base_type(TypeId id) const -> TypeId;

    Enums enums_;
    EnumArrays enum_arrays_;
    IntegerScalars integer_scalars_;
    std::vector<TypeId> floating_point_base_types_;
    Records records_;
    Soas soas_;
    TaggedUnions tagged_unions_;

    std::vector<TypeId> types_;
    ioj::EnumArray<std::vector<StringId>, TypeKind> names_;
    ioj::EnumArray<std::vector<TypeBitWidth>, TypeKind> bit_widths_;
};

}
