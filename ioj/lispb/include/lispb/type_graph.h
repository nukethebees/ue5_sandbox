#pragma once

#include <ioj/enum_array.h>
#include <ioj/frame_array.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/records.h>
#include <lispb/soas.h>
#include <lispb/tagged_unions.h>
#include <lispb/type_id.h>

#include <cstdint>
#include <span>

namespace lispb {

using TypeBitWidth = std::uint16_t;

class TypeGraph {
  public:
    explicit TypeGraph(ioj::Strings& strings);

    auto register_type(TypeKind kind, StringId name) -> TypeId;

    auto bit_width(TypeId id) const -> TypeBitWidth;
    auto is_signed_integer(TypeId id) const -> bool;
    auto floating_point_format(TypeId id) const -> FloatingPointFormat;
    auto name(TypeId id) const -> StringId;
    auto types() const -> std::span<TypeId const> { return types_; }

    auto enums() const -> Enums const& { return enums_; }
    auto enum_arrays() const -> EnumArrays const& { return enum_arrays_; }
    auto integer_scalars() const -> IntegerScalars const& { return integer_scalars_; }
    auto records() const -> Records const& { return records_; }
    auto soas() const -> Soas const& { return soas_; }
    auto tagged_unions() const -> TaggedUnions const& { return tagged_unions_; }

  private:
    friend class Interpreter;

    auto integer_base_type(TypeId id) const -> TypeId;

    ioj::Strings& strings_;

    Enums enums_;
    EnumArrays enum_arrays_;
    IntegerScalars integer_scalars_;
    ioj::VirtualArray<TypeId> floating_point_base_types_;
    Records records_;
    Soas soas_;
    TaggedUnions tagged_unions_;

    ioj::VirtualArray<TypeId> types_;
    ioj::EnumArray<ioj::FrameArray<StringId>, TypeKind> names_;
    ioj::EnumArray<ioj::FrameArray<TypeBitWidth>, TypeKind> bit_widths_;
};

}
