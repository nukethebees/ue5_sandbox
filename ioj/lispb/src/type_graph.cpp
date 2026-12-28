#include <lispb/type_graph.h>

#include "semantic_columns.h"
#include <ioj/require.h>

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstdint>
#include <utility>

namespace lispb {

auto metadata_row(TypeId id) -> std::uint32_t {
    switch (id.kind()) {
        case TypeKind::Boolean:
        case TypeKind::Macro:
        case TypeKind::ExportCpp:
        case TypeKind::ExportS7:
            return 0;
        case TypeKind::FloatingPointScalar:
            return id.floating_point_scalar().value();
        case TypeKind::Enumeration:
            return id.enumeration().value();
        case TypeKind::IntegerScalar:
            return id.integer_scalar().value();
        case TypeKind::Record:
            return id.record().value();
        case TypeKind::Table:
            return id.table().value();
        case TypeKind::TaggedUnion:
            return id.tagged_union().value();
        case TypeKind::EnumArray:
            return id.enum_array().value();
        case TypeKind::SignedInteger:
        case TypeKind::UnsignedInteger:
        case TypeKind::FloatingPoint:
        case TypeKind::Nil:
            std::unreachable();
    }
    std::unreachable();
}

TypeGraph::TypeGraph(Strings& strings)
    : strings_{strings} {}

auto TypeGraph::declaration_id(TypeKind kind, TypeLocalIdx index) -> TypeId {
    switch (kind) {
        case TypeKind::FloatingPointScalar:
            return TypeId::make_floating_point_scalar(index);
        case TypeKind::Enumeration:
            return TypeId::make_enumeration(index);
        case TypeKind::IntegerScalar:
            return TypeId::make_integer_scalar(index);
        case TypeKind::Record:
            return TypeId::make_record(index);
        case TypeKind::Table:
            return TypeId::make_table(index);
        case TypeKind::TaggedUnion:
            return TypeId::make_tagged_union(index);
        case TypeKind::EnumArray:
            return TypeId::make_enum_array(index);
        case TypeKind::Boolean:
        case TypeKind::Macro:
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

auto TypeGraph::register_type(TypeKind kind, StringId name) -> TypeId {
    assert(!is_fundamental_integer(kind) && kind != TypeKind::FloatingPoint);
    ioj::require(kind != TypeKind::Nil, "Nil cannot be registered");

    auto& names{names_[kind]};
    auto const size{names.size()};
    assert(size <= TypeLocalIdx::value_layout.value_mask);
    names.push_back(name);
    if (!is_integer(kind) && !is_floating_point(kind)) {
        bit_widths_[kind].emplace_back();
    }

    switch (kind) {
        case TypeKind::Boolean:
            bit_widths_[kind].back() = 1;
            return types_.emplace_back(TypeId::make_boolean());
        case TypeKind::Macro:
            return types_.emplace_back(TypeId::make_macro());
        case TypeKind::ExportCpp:
            return types_.emplace_back(TypeId::make_export_cpp());
        case TypeKind::ExportS7:
            return types_.emplace_back(TypeId::make_export_s7());
        case TypeKind::Enumeration:
            detail::append_defaults(enums_.value_ranges,
                                    enums_.description,
                                    enums_.enum_array,
                                    enums_.signedness,
                                    enums_.contiguous,
                                    enums_.helpers,
                                    enums_.contiguous_groups);
            break;
        case TypeKind::Record: {
            auto& rows{records_};
            rows.comparison.push_back(lispb::LanguageKeyword::None);
            detail::append_defaults(rows.packed,
                                    rows.invalid_value,
                                    rows.generate_member_names,
                                    rows.accessor_enum,
                                    rows.member_ranges,
                                    rows.constructor_members);
            break;
        }
        case TypeKind::TaggedUnion:
            tagged_unions_.case_ranges.emplace_back();
            break;
        case TypeKind::Table:
            soas_.member_ranges.emplace_back();
            break;
        case TypeKind::FloatingPointScalar:
        case TypeKind::IntegerScalar:
        case TypeKind::EnumArray:
            break;
        case TypeKind::SignedInteger:
        case TypeKind::UnsignedInteger:
        case TypeKind::FloatingPoint:
        case TypeKind::Nil:
            std::unreachable();
    }

    return types_.emplace_back(
        declaration_id(kind, TypeLocalIdx{static_cast<std::uint32_t>(size)}));
}

auto TypeGraph::register_type(TypeKind kind, std::string_view name) -> TypeId {
    return register_type(kind, strings_.intern(name));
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
    if (is_floating_point(id.kind())) {
        return floating_point_format(id) == FloatingPointFormat::Ieee754Binary32 ? 32 : 64;
    }

    if (is_integer(id.kind())) {
        auto const base{integer_base_type(id)};
        return base.kind() == TypeKind::SignedInteger ? base.signed_integer().value()
                                                      : base.unsigned_integer().value();
    }

    auto const row{metadata_row(id)};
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
    auto const row{metadata_row(id)};
    assert(row < names_[id.kind()].size());
    return names_[id.kind()][row];
}

}
