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
#include <vector>

namespace lispb {

auto SemanticAnalyzer::finalize() -> DiagnosticId {
    using Result = DiagnosticId;

    RETURN_IF_ERROR(check_cycles(Edges::tables));
    for (auto type : graph.types()) {
        RETURN_IF_ERROR(resolve_definition(type));
    }

    return check_cycles(Edges::aggregate);
}

auto SemanticAnalyzer::str(StringId id) const -> std::string {
    return std::string{diagnostics.strings().view(id)};
}
auto SemanticAnalyzer::declaration_name(TypeId id) const -> std::string {
    return str(graph.name(id));
}

auto SemanticAnalyzer::validate_enum_array(TypeId array) -> DiagnosticId {

    auto const& arrays{graph.enum_arrays};
    auto const name{str(graph.name(array))};

    auto const context{std::format("Enum-array '{}'", name)};

    auto const row{array.index()};
    auto const index{arrays.index_type[row]};
    auto const source{index.type};
    if (source.kind() != TypeKind::Enum || !graph.enums.enum_array[source.index()] ||
        !index.plain()) {
        return diagnostics.add<DiagnosticKind::IndexMustBeAnEnumWithEnumArrayTrue>({}, context);
    }

    auto const value{arrays.value_type[row]};
    if (value.type.kind() == TypeKind::EnumArray) {
        return diagnostics.add<DiagnosticKind::CannotContainAnotherEnumArray>({}, context);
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
        states[kind].resize(graph.count(kind));
    }

    std::vector<TypeId> path;
    auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        assert(type.is_valid());
        auto& rows{states[type.kind()]};
        assert(type.index() < rows.size());
        auto& state{rows[type.index()]};
        if (state == 2) {
            return {};
        }

        if (state == 1) {
            if (edges == Edges::tables) {
                return diagnostics.add<DiagnosticKind::CyclicNestedSoa>({}, declaration_name(type));
            }

            std::string message;

            for (auto it{std::ranges::find(path, type)}; it != path.end(); ++it) {
                message += declaration_name(*it) + " -> ";
            }

            message += declaration_name(type);
            return diagnostics.add<DiagnosticKind::IllegalByValueAggregateCycle>({}, message);
        }

        state = 1;
        path.push_back(type);
        auto follow = [&](TypeId next) { return self(self, next); };

        if (edges == Edges::tables) {
            if (type.kind() == TypeKind::Table) {
                for (auto member : graph.soas.members(type)) {
                    if (auto const child{graph.soas.nested(member)}; child.is_valid()) {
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

    for (auto type : graph.types()) {
        RETURN_IF_ERROR(visit(visit, type));
    }

    return {};
}

auto SemanticAnalyzer::resolve_table(TypeId type) -> DiagnosticId {
    auto const& soas{graph.soas};
    auto const start{soas.member_ranges[type.index()].start()};
    for (auto member : soas.members(type)) {
        auto const name{soas.column_name[member]};
        auto const previous{std::span{soas.column_name}.subspan(start, member - start)};
        if (std::ranges::contains(previous, name)) {
            return diagnostics.add<DiagnosticKind::ContainsDuplicateName>(
                {}, std::format("Table '{}' columns", str(graph.name(type))), str(name));
        }
    }

    std::set<std::string> paths;
    return soas.visit_names(
        diagnostics.strings(), type, [&](std::string const& name, TypeId) -> DiagnosticId {
            if (!paths.insert(name).second) {
                return diagnostics.add<DiagnosticKind::SingleAllocationFlattenedLeafNameCollision>(
                    {}, name);
            }
            return {};
        });
}

auto SemanticAnalyzer::resolve_width(TypeId type) -> DiagnosticId {
    assert(type.is_valid());
    auto& widths{graph.bit_widths_[type.kind()]};
    assert(type.index() < widths.size());
    auto& width{widths[type.index()]};

    switch (type.kind()) {
        case TypeKind::Boolean:
            width = 1;
            break;
        case TypeKind::Record: {
            for (auto member : graph.records.members(type)) {
                auto const ref{graph.records.member_type[member]};
                auto const bits{ref.plain() ? graph.bit_width(ref.type) : TypeBitWidth{}};
                if (!bits || bits > std::numeric_limits<TypeBitWidth>::max() - width) {
                    width = 0;
                    break;
                }
                width += bits;
            }

            if (!width && graph.records.packed[type.index()]) {
                return diagnostics.add<DiagnosticKind::PackedProjectionHasNoFixedWidthEncoding>(
                    {}, str(graph.name(type)));
            }
            break;
        }
        case TypeKind::TaggedUnion: {
            auto const& unions{graph.tagged_unions};
            TypeBitWidth payload{};
            auto const cases{unions.cases(type)};
            auto const row{type.index()};
            auto const count{cases.size()};
            for (std::size_t i{}; i < count; ++i) {
                if (!cases[i].is_valid()) {
                    continue;
                }

                auto const bits{graph.bit_width(cases[i])};
                if (!bits) {
                    auto const value{graph.enums.values(unions.tags[row])[i]};
                    return diagnostics
                        .add<DiagnosticKind::TaggedUnionPayloadHasNoFixedWidthEncoding>(
                            {}, str(graph.enums.enumerator_name[value]), str(graph.name(type)));
                }

                payload = std::max(payload, bits);
            }

            auto const tag{graph.bit_width(unions.tags[row])};
            if (payload > 64 - tag) {
                return diagnostics
                    .add<DiagnosticKind::TaggedUnionDiscriminatorAndPayloadExceedTheEncoding>(
                        {}, str(graph.name(type)));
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

    auto follow = [&](TypeExpression reference) -> DiagnosticId {
        using Result = DiagnosticId;

        if (reference.type.is_valid() && reference.by_value()) {
            RETURN_IF_ERROR(visit(reference.type));
        }

        return {};
    };

    switch (type.kind()) {
        case TypeKind::EnumArray:
            RETURN_IF_ERROR(follow(graph.enum_arrays.value_type[type.index()]));

            break;
        case TypeKind::Record: {
            for (auto const id : graph.records.members(type)) {
                RETURN_IF_ERROR(follow(graph.records.member_type[id]));
            }
            break;
        }
        case TypeKind::TaggedUnion:
            RETURN_IF_ERROR(visit(graph.tagged_unions.tags[type.index()]));
            for (auto payload : graph.tagged_unions.cases(type)) {
                if (payload.is_valid()) {
                    RETURN_IF_ERROR(visit(payload));
                }
            }
            break;

        default:
            break;
    }

    return {};
}

auto TypeGraph::register_type(TypeKind kind) -> TypeId {
    auto& names{names_[kind]};
    auto const size{names.size()};
    assert(size <= TypeId::index_layout.value_mask);
    auto const index{static_cast<std::uint32_t>(size)};

    switch (kind) {
        case TypeKind::Enum:
            detail::append_defaults(enums.value_ranges,
                                    enums.description,
                                    enums.enum_array,
                                    enums.signedness,
                                    enums.contiguous,
                                    enums.helpers,
                                    enums.contiguous_groups);
            break;
        case TypeKind::EnumArray: {
            auto& rows{enum_arrays};

            detail::append_defaults(rows.index_type, rows.value_type);
            break;
        }
        case TypeKind::Record: {
            auto& rows{records};
            rows.comparison.push_back(lispb::LanguageKeyword::None);
            detail::append_defaults(rows.packed,
                                    rows.invalid_value,
                                    rows.generate_member_names,
                                    rows.accessor_enum,
                                    rows.member_ranges,
                                    rows.constructor_members);
            break;
        }
        case TypeKind::TaggedUnion: {
            auto& rows{tagged_unions};

            detail::append_defaults(rows.tags, rows.case_ranges);
            break;
        }
        case TypeKind::Table: {
            auto& rows{soas};

            detail::append_defaults(rows.member_ranges, rows.equivalent_type);
            break;
        }
        case TypeKind::FloatingPoint:
            float_formats.emplace_back();
            break;
        default:
            break;
    }

    detail::append_defaults(names, bit_widths_[kind]);
    return types_.emplace_back(index, kind);
}

auto TypeGraph::bit_width(TypeId const id) const -> TypeBitWidth {
    assert(id.is_valid());
    assert(id.index() < bit_widths_[id.kind()].size());
    return bit_widths_[id.kind()][id.index()];
}

auto TypeGraph::name(TypeId const id) const -> StringId {
    assert(id.is_valid());
    assert(id.index() < names_[id.kind()].size());
    return names_[id.kind()][id.index()];
}

}
