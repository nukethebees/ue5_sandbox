#include <lispb/type_graph.h>

#include "semantic_analysis.h"
#include "semantic_columns.h"
#include <ioj/enum_array.h>

#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tagged_unions.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <limits>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace lispb {

auto SemanticAnalyzer::finalize() -> DiagnosticId {
    using Result = DiagnosticId;

    RETURN_IF_ERROR(check_cycles(Edges::tables));
    for (auto type : graph_.types()) {
        RETURN_IF_ERROR(resolve_definition(type));
    }

    return check_cycles(Edges::aggregate);
}

auto SemanticAnalyzer::validate_enum_array(TypeId array) -> DiagnosticId {
    auto const& arrays{graph_.enum_arrays_};
    auto const context{
        std::format("Enum-array '{}'", diagnostics_.strings().view(graph_.name(array)))};

    auto const row{array.enum_array().value()};
    auto const index{arrays.index_type[row]};
    if (index.kind() != TypeKind::Enumeration ||
        !graph_.enums_.enum_array[index.enumeration().value()]) {
        return diagnostics_.add<DiagnosticKind::IndexMustBeAnEnumWithEnumArrayTrue>({}, context);
    }

    if (arrays.value_type[row].kind() == TypeKind::EnumArray) {
        return diagnostics_.add<DiagnosticKind::CannotContainAnotherEnumArray>({}, context);
    }

    return {};
}

auto SemanticAnalyzer::resolve_definition(TypeId type) -> DiagnosticId {
    switch (type.kind()) {
        case TypeKind::EnumArray:
            return validate_enum_array(type);
        case TypeKind::Table:
            return resolve_table(type);
        case TypeKind::Record:
            return resolve_record(type);
        default:
            return {};
    }
}

auto SemanticAnalyzer::check_cycles(Edges edges) -> DiagnosticId {
    using Result = DiagnosticId;

    ioj::EnumArray<std::vector<std::uint8_t>, TypeKind> states;
    auto const kind_count{states.size()};
    for (std::size_t i{}; i < kind_count; ++i) {
        auto const kind{static_cast<TypeKind>(i)};
        states[kind].resize(graph_.count(kind));
    }

    std::vector<TypeId> path;
    auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        auto& rows{states[type.kind()]};
        auto const row{metadata_row(type)};
        assert(row < rows.size());
        auto& state{rows[row]};
        if (state == 2) {
            return {};
        }

        if (state == 1) {
            if (edges == Edges::tables) {
                return diagnostics_.add<DiagnosticKind::CyclicNestedSoa>({}, graph_.name(type));
            }

            auto const& strings{diagnostics_.strings()};
            std::string message;

            for (auto it{std::ranges::find(path, type)}; it != path.end(); ++it) {
                message += strings.view(graph_.name(*it));
                message += " -> ";
            }

            message += strings.view(graph_.name(type));
            return diagnostics_.add<DiagnosticKind::IllegalByValueAggregateCycle>({}, message);
        }

        state = 1;
        path.push_back(type);
        auto follow = [&](TypeId next) { return self(self, next); };

        if (edges == Edges::tables) {
            if (type.kind() == TypeKind::Table) {
                for (auto member : graph_.soas_.members(type)) {
                    auto const child{graph_.soas_.column_type[member]};
                    if (child.kind() == TypeKind::Table) {
                        RETURN_IF_ERROR(follow(child));
                    }
                }
            }
        } else {
            RETURN_IF_ERROR(aggregate_edges(type, follow));
        }

        path.pop_back();
        if (edges == Edges::aggregate) {
            RETURN_IF_ERROR(resolve_width(type));
        }

        state = 2;
        return {};
    };

    for (auto type : graph_.types()) {
        RETURN_IF_ERROR(visit(visit, type));
    }

    return {};
}

auto SemanticAnalyzer::resolve_table(TypeId type) -> DiagnosticId {
    auto const& soas{graph_.soas_};
    auto const start{soas.member_ranges[type.table().value()].start()};
    for (auto member : soas.members(type)) {
        auto const name{soas.column_name[member]};
        auto const previous{std::span{soas.column_name}.subspan(start, member - start)};
        if (std::ranges::contains(previous, name)) {
            return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                {},
                std::format("Table '{}' columns", diagnostics_.strings().view(graph_.name(type))),
                name);
        }
    }

    std::set<std::string> paths;
    return soas.visit_names(
        diagnostics_.strings(), type, [&](std::string const& name) -> DiagnosticId {
            if (!paths.insert(name).second) {
                return diagnostics_.add<DiagnosticKind::SingleAllocationFlattenedLeafNameCollision>(
                    {}, name);
            }
            return {};
        });
}

auto SemanticAnalyzer::resolve_width(TypeId type) -> DiagnosticId {
    if (is_integer(type.kind()) || is_floating_point(type.kind())) {
        return {};
    }

    auto& widths{graph_.bit_widths_[type.kind()]};
    auto const row{metadata_row(type)};
    assert(row < widths.size());
    auto& width{widths[row]};

    switch (type.kind()) {
        case TypeKind::Boolean:
            width = 1;
            break;
        case TypeKind::Record: {
            for (auto member : graph_.records_.members(type)) {
                auto const bits{graph_.bit_width(graph_.records_.member_type[member])};
                if (!bits || bits > std::numeric_limits<TypeBitWidth>::max() - width) {
                    width = 0;
                    break;
                }
                width += bits;
            }

            if (!width && graph_.records_.packed[row]) {
                return diagnostics_.add<DiagnosticKind::PackedProjectionHasNoFixedWidthEncoding>(
                    {}, graph_.name(type));
            }
            break;
        }
        case TypeKind::TaggedUnion: {
            auto const& unions{graph_.tagged_unions_};
            TypeBitWidth payload{};
            auto const cases{unions.cases(type)};
            auto const count{cases.size()};
            for (std::size_t i{}; i < count; ++i) {
                if (!cases[i]) {
                    continue;
                }

                auto const bits{graph_.bit_width(*cases[i])};
                if (!bits) {
                    auto const value{graph_.enums_.values(unions.tags[row])[i]};
                    return diagnostics_
                        .add<DiagnosticKind::TaggedUnionPayloadHasNoFixedWidthEncoding>(
                            {}, graph_.enums_.enumerator_name[value], graph_.name(type));
                }

                payload = std::max(payload, bits);
            }

            auto const tag{graph_.bit_width(unions.tags[row])};
            if (payload > 64 - tag) {
                return diagnostics_
                    .add<DiagnosticKind::TaggedUnionDiscriminatorAndPayloadExceedTheEncoding>(
                        {}, graph_.name(type));
            }
            width = static_cast<TypeBitWidth>(tag + payload);
            break;
        }
        default:
            break;
    }
    return {};
}

auto SemanticAnalyzer::aggregate_edges(TypeId type, auto visit) const -> DiagnosticId {
    using Result = DiagnosticId;

    switch (type.kind()) {
        case TypeKind::EnumArray:
            RETURN_IF_ERROR(visit(graph_.enum_arrays_.value_type[type.enum_array().value()]));
            break;
        case TypeKind::Record: {
            for (auto const id : graph_.records_.members(type)) {
                RETURN_IF_ERROR(visit(graph_.records_.member_type[id]));
            }
            break;
        }
        case TypeKind::TaggedUnion:
            RETURN_IF_ERROR(visit(graph_.tagged_unions_.tags[type.tagged_union().value()]));
            for (auto payload : graph_.tagged_unions_.cases(type)) {
                if (payload) {
                    RETURN_IF_ERROR(visit(*payload));
                }
            }
            break;

        default:
            break;
    }

    return {};
}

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
            std::unreachable();
    }
    std::unreachable();
}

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
            std::unreachable();
    }
    std::unreachable();
}

auto TypeGraph::register_type(TypeKind kind) -> TypeId {
    assert(!is_fundamental_integer(kind) && kind != TypeKind::FloatingPoint);
    auto& names{names_[kind]};
    auto const size{names.size()};
    assert(size <= TypeLocalIdx::value_layout.value_mask);
    names.emplace_back();
    if (!is_integer(kind) && !is_floating_point(kind)) {
        bit_widths_[kind].emplace_back();
    }

    switch (kind) {
        case TypeKind::Boolean:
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
        case TypeKind::Table: {
            auto& rows{soas_};

            detail::append_defaults(rows.member_ranges, rows.equivalent_type);
            break;
        }
        case TypeKind::FloatingPointScalar:
        case TypeKind::IntegerScalar:
        case TypeKind::EnumArray:
            break;
        case TypeKind::SignedInteger:
        case TypeKind::UnsignedInteger:
        case TypeKind::FloatingPoint:
            std::unreachable();
    }

    return types_.emplace_back(
        declaration_id(kind, TypeLocalIdx{static_cast<std::uint32_t>(size)}));
}

void TypeGraph::register_tag() {
    tagged_unions_.tags.push_back(register_type(TypeKind::Enumeration));
}

void TypeGraph::set_name(TypeId id, StringId name) {
    auto const row{metadata_row(id)};
    assert(row < names_[id.kind()].size());
    names_[id.kind()][row] = name;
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
