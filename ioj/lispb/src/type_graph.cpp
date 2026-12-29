#include <lispb/type_graph.h>

#include <ioj/strings.h>

#include <lispb/builtin_function.h>
#include <lispb/indices.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstdint>
#include <format>
#include <utility>

namespace lispb {

TypeGraph::TypeGraph(ioj::Strings& strings)
    : strings_{strings} {}

auto TypeGraph::register_type(TypeKind kind, StringId name) -> TypeId {
    assert(!is_fundamental_integer(kind) && kind != TypeKind::FloatingPoint);
    assert(kind != TypeKind::Boolean && kind != TypeKind::ExportCpp && kind != TypeKind::ExportS7 &&
           kind != TypeKind::Nil);

    auto& names{names_[kind]};
    auto const size{names.size()};
    assert(size <= TypeLocalIdx::value_layout.value_mask);
    TypeLocalIdx const index{static_cast<std::uint32_t>(size)};

    names.push_back(name);
    if (!is_integer(kind) && !is_floating_point(kind)) {
        bit_widths_[kind].emplace_back();
    }

    switch (kind) {
        case TypeKind::Enumeration:
            return types_.emplace_back(TypeId::make_enumeration(index));
        case TypeKind::Record:
            return types_.emplace_back(TypeId::make_record(index));
        case TypeKind::TaggedUnion:
            return types_.emplace_back(TypeId::make_tagged_union(index));
        case TypeKind::Table:
            return types_.emplace_back(TypeId::make_table(index));
        case TypeKind::FloatingPointScalar:
            return types_.emplace_back(TypeId::make_floating_point_scalar(index));
        case TypeKind::IntegerScalar:
            return types_.emplace_back(TypeId::make_integer_scalar(index));
        case TypeKind::EnumArray:
            return types_.emplace_back(TypeId::make_enum_array(index));
        case TypeKind::Boolean:
        case TypeKind::ExportCpp:
        case TypeKind::ExportS7:
        case TypeKind::SignedInteger:
        case TypeKind::UnsignedInteger:
        case TypeKind::FloatingPoint:
        case TypeKind::Nil:
            std::unreachable();
    }

    std::unreachable();
}

auto TypeGraph::integer_base_type(TypeId id) const -> TypeId {
    if (is_fundamental_integer(id.kind())) {
        return id;
    }

    auto const row{id.integer_scalar().value()};
    assert(row < integer_scalars_.base_types.size());
    return integer_scalars_.base_types[row];
}

auto TypeGraph::bit_width(TypeId const id) const -> TypeBitWidth {
    switch (id.kind()) {
        case TypeKind::Boolean:
            return 1;
        case TypeKind::ExportCpp:
        case TypeKind::ExportS7:
            return 0;
        default:
            break;
    }

    if (is_floating_point(id.kind())) {
        return floating_point_format(id) == FloatingPointFormat::Ieee754Binary32 ? 32 : 64;
    }

    if (is_integer(id.kind())) {
        auto const base{integer_base_type(id)};
        return base.kind() == TypeKind::SignedInteger ? base.signed_integer().value()
                                                      : base.unsigned_integer().value();
    }

    auto const row{id.metadata_row()};
    assert(row < bit_widths_[id.kind()].size());
    return bit_widths_[id.kind()][row];
}

auto TypeGraph::is_signed_integer(TypeId id) const -> bool {
    return is_integer(id.kind()) && integer_base_type(id).kind() == TypeKind::SignedInteger;
}

auto TypeGraph::floating_point_format(TypeId id) const -> FloatingPointFormat {
    if (id.kind() == TypeKind::FloatingPoint) {
        return id.floating_point();
    }

    auto const row{id.floating_point_scalar().value()};
    assert(row < floating_point_base_types_.size());
    return floating_point_base_types_[row].floating_point();
}

auto TypeGraph::name(TypeId const id) const -> StringId {
    switch (id.kind()) {
        case TypeKind::Boolean:
            return strings_.intern("bool");
        case TypeKind::ExportCpp:
            return strings_.intern(to_serialized_string(BuiltinFunction::ExportCpp));
        case TypeKind::ExportS7:
            return strings_.intern(to_serialized_string(BuiltinFunction::ExportS7));
        case TypeKind::FloatingPoint:
            return strings_.intern(
                floating_point_format(id) == FloatingPointFormat::Ieee754Binary32 ? "f32" : "f64");
        default:
            break;
    }

    if (is_fundamental_integer(id.kind())) {
        return strings_.intern(
            std::format("{}{}", is_signed_integer(id) ? 'i' : 'u', bit_width(id)));
    }

    auto const row{id.metadata_row()};
    assert(row < names_[id.kind()].size());
    return names_[id.kind()][row];
}

}
