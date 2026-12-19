#include <lispb/type_graph.h>

#include "schema_analysis.h"
#include "schema_columns.h"

#include <lispb/child_occurrences.h>
#include <lispb/declaration_indices.h>
#include <lispb/declaration_schema.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_model.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tagged_unions.h>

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

auto SchemaAnalyzer::finalize() -> DiagnosticId {
    using Result = DiagnosticId;

    RETURN_IF_ERROR(check_cycles(Edges::tables));
    for (auto type : graph.types()) {
        RETURN_IF_ERROR(resolve_definition(type));
    }

    return check_cycles(Edges::aggregate);
}

auto SchemaAnalyzer::str(StringId id) const -> std::string {
    return std::string{diagnostics.strings().view(id)};
}
auto SchemaAnalyzer::declaration_name(TypeId id) const -> std::string {
    return str(graph.name(id));
}

auto SchemaAnalyzer::validate_enum_array(TypeId array) -> DiagnosticId {

    auto const& arrays{graph.enum_arrays};
    auto const name{str(graph.name(array))};

    auto const context{std::format("Enum-array '{}'", name)};

    auto const index{arrays.index_type[array]};
    auto const source{index.type};
    if (source.kind() != LanguageKeyword::enum_ ||
        !graph.enums.metadata.enum_array()[Enums::Indexing::offset(source)] || !index.plain()) {
        return diagnostics.add<DiagnosticKind::index_must_be_an_enum_with_enum_array_true>({},
                                                                                           context);
    }

    auto const value{arrays.value_type[array]};
    if (value.type.kind() == LanguageKeyword::enum_array) {
        return diagnostics.add<DiagnosticKind::cannot_contain_another_enum_array>({}, context);
    }

    return {};
}

auto SchemaAnalyzer::validate_tagged_union(TypeId owner) -> DiagnosticId {
    auto const& unions{graph.tagged_unions};
    auto const name{str(graph.name(owner))};

    auto const tag{unions.tags[owner]};
    auto const& domains{graph.enums};
    auto const row{Enums::Indexing::offset(tag)};
    auto const metadata{domains.metadata.view().resolve()};

    if (!metadata.unique_codes()[row] || metadata.minimum_value()[row].negative) {
        return diagnostics
            .add<DiagnosticKind::tagged_union_needs_unique_nonnegative_numeric_tag_codes>({}, name);
    }

    return {};
}

auto SchemaAnalyzer::enum_array_field_names(TypeId enumeration) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const& enums{graph.enums};
    auto const values{enums.values(enumeration)};

    std::vector<StringId> names;
    names.reserve(values.size());
    std::set<StringId> seen;

    for (auto const value : values) {
        auto const name{
            enums.enumerator_serialized_name[value].value_or(enums.enumerator_name[value])};
        auto const key{diagnostics.strings().view(name)};
        if (key.empty() ||
            key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                std::string_view::npos) {
            return err<Result>(diagnostics.add<DiagnosticKind::invalid_s7_field_name>({}, key));
        }

        if (!seen.insert(name).second) {
            return err<Result>(diagnostics.add<DiagnosticKind::duplicate_s7_field_name>({}, key));
        }

        names.push_back(name);
    }

    return ok<Result>(std::move(names));
}

auto SchemaAnalyzer::resolve_definition(TypeId type) -> DiagnosticId {
    using Result = DiagnosticId;
    switch (type.kind()) {
        case LanguageKeyword::enum_array: {
            RETURN_IF_ERROR(validate_enum_array(type));
            auto& arrays{graph.enum_arrays};
            if (arrays.s7_projection[type]) {
                ASSIGN_OR_RETURN(arrays.field_names[type],
                                 enum_array_field_names(arrays.index_type.type(type)));
            }
            return {};
        }
        case LanguageKeyword::tagged_union:
            return validate_tagged_union(type);
        case LanguageKeyword::record:
            return resolve_record(type);
        default:
            return {};
    }
}

auto SchemaAnalyzer::check_cycles(Edges edges) -> DiagnosticId {
    using Result = DiagnosticId;

    std::vector<std::uint8_t> states(graph.slot_count());
    std::vector<TypeId> path;
    auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        auto& state{states[graph.index(type)]};
        if (state == 2) {
            return {};
        }

        if (state == 1) {
            if (edges == Edges::tables) {
                return diagnostics.add<DiagnosticKind::cyclic_nested_soa>({},
                                                                          declaration_name(type));
            }

            std::string message;

            for (auto it{std::ranges::find(path, type)}; it != path.end(); ++it) {
                message += declaration_name(*it) + " -> ";
            }

            message += declaration_name(type);
            return diagnostics.add<DiagnosticKind::illegal_by_value_aggregate_cycle>({}, message);
        }

        state = 1;
        path.push_back(type);
        auto follow = [&](TypeId next) { return self(self, next); };

        if (edges == Edges::tables) {
            RETURN_IF_ERROR(resolve_table(type, follow));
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

auto SchemaAnalyzer::resolve_table(TypeId type, auto follow) -> DiagnosticId {
    using Result = DiagnosticId;

    if (type.kind() != LanguageKeyword::table) {
        return {};
    }

    auto& soas{graph.soas};
    auto& mapped{soas.mapped[type]};
    mapped = is_valid(soas.equivalent_type.type(type));

    std::set<std::string> leaves;
    auto append = [&](TableColumn column) -> DiagnosticId {
        auto const member{column.path.back()};
        auto const& name{column.name};
        if (!is_valid(soas.nested(member)) && !leaves.insert(name).second) {
            return diagnostics.add<DiagnosticKind::single_allocation_flattened_leaf_name_collision>(
                {}, name);
        }

        soas.columns[type].push_back(std::move(column));
        return {};
    };

    for (auto member : soas.members[type]) {
        auto const name{soas.column_name[member]};
        if (!soas.direct[type].emplace(name, member).second) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, std::format("Table '{}' columns", str(graph.name(type))), str(name));
        }

        mapped &= soas.column_equivalent_member[member].has_value();
        auto const child{soas.nested(member)};
        RETURN_IF_ERROR(append({str(name), {member}}));
        if (is_valid(child)) {
            RETURN_IF_ERROR(follow(child));
            mapped &= soas.mapped[child];

            for (auto const& leaf : soas.columns[child]) {
                TableColumn column{std::format("{}_{}", str(name), leaf.name), {member}};
                column.path.append_range(leaf.path);
                RETURN_IF_ERROR(append(std::move(column)));
            }
        }
    }

    return {};
}

auto SchemaAnalyzer::resolve_width(TypeId type) -> DiagnosticId {
    auto& width{graph.bit_widths_[graph.index(type)]};
    auto const& children{semantic.children};
    auto const child_width = [&](ResolvedChildId id) {
        auto const ref{children.type[id]};
        return ref.plain() ? graph.bit_width(ref.type) : TypeBitWidth{};
    };

    switch (type.kind()) {
        case LanguageKeyword::bool_:
            width = 1;
            break;
        case LanguageKeyword::integer_scalar:
            width = graph.integer_scalars.bit_width[type].get();
            break;
        case LanguageKeyword::enum_:
            width = graph.enums.metadata.width()[Enums::Indexing::offset(type)];
            break;
        case LanguageKeyword::record: {
            for (auto member : graph.records.members[type]) {
                auto const bits{child_width(member)};
                if (!bits || bits > std::numeric_limits<TypeBitWidth>::max() - width) {
                    width = 0;
                    break;
                }
                width += bits;
            }

            if (!width && graph.records.packed[type]) {
                return diagnostics
                    .add<DiagnosticKind::packed_projection_has_no_fixed_width_encoding>(
                        {}, str(graph.name(type)));
            }
            break;
        }
        case LanguageKeyword::tagged_union: {
            auto const& unions{graph.tagged_unions};
            TypeBitWidth payload{};
            auto const cases{unions.cases(type)};
            auto const count{cases.size()};
            for (std::size_t i{}; i < count; ++i) {
                if (!is_valid(cases[i])) {
                    continue;
                }

                auto const bits{graph.bit_width(cases[i])};
                if (!bits) {
                    auto const value{graph.enums.values(unions.tags[type])[i]};
                    return diagnostics
                        .add<DiagnosticKind::tagged_union_payload_has_no_fixed_width_encoding>(
                            {}, str(graph.enums.enumerator_name[value]), str(graph.name(type)));
                }

                payload = std::max(payload, bits);
            }

            auto const tag{graph.bit_width(unions.tags[type])};
            if (payload > 64 - tag) {
                return diagnostics.add<
                    DiagnosticKind::tagged_union_discriminator_and_payload_exceed_the_encoding>(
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

auto SchemaAnalyzer::aggregate_edges(TypeId type, auto visit) const -> DiagnosticId {
    using Result = DiagnosticId;

    auto follow = [&](TypeExpression reference) -> DiagnosticId {
        using Result = DiagnosticId;

        if (is_valid(reference.type) && reference.by_value()) {
            RETURN_IF_ERROR(visit(reference.type));
        }

        return {};
    };

    switch (type.kind()) {
        case LanguageKeyword::enum_array:
            RETURN_IF_ERROR(follow(graph.enum_arrays.value_type[type]));

            break;
        case LanguageKeyword::record: {
            for (auto const id : graph.records.members[type]) {
                RETURN_IF_ERROR(follow(semantic.children.type[id]));
            }
            break;
        }
        case LanguageKeyword::tagged_union:
            RETURN_IF_ERROR(visit(graph.tagged_unions.tags[type]));
            for (auto payload : graph.tagged_unions.cases(type)) {
                if (is_valid(payload)) {
                    RETURN_IF_ERROR(visit(payload));
                }
            }
            break;

        default:
            break;
    }

    return {};
}

auto TypeGraph::register_type(LanguageKeyword kind) -> TypeId {
    switch (kind) {
        case LanguageKeyword::external_type:
            external_defaults.emplace_back();
            break;
        case LanguageKeyword::enum_:
            detail::append_defaults(enums.value_ranges, enums.helpers);
            break;
        case LanguageKeyword::enum_array: {
            auto& rows{enum_arrays};

            detail::append_defaults(
                rows.s7_projection, rows.field_names, rows.index_type, rows.value_type);
            break;
        }
        case LanguageKeyword::record: {
            auto& rows{records};
            rows.comparison.push_back(lispb::LanguageKeyword::none);
            detail::append_defaults(rows.packed,
                                    rows.invalid_value,
                                    rows.generate_member_names,
                                    rows.readers,
                                    rows.accessor_enum,
                                    rows.arguments,
                                    rows.s7_projection,
                                    rows.members);
            break;
        }
        case LanguageKeyword::tagged_union: {
            auto& rows{tagged_unions};

            detail::append_defaults(rows.tags, rows.case_ranges);
            break;
        }
        case LanguageKeyword::table: {
            auto& rows{soas};

            detail::append_defaults(
                rows.members, rows.equivalent_type, rows.direct, rows.columns, rows.mapped);
            break;
        }
        case LanguageKeyword::integer_scalar:
            break;
        default:
            break;
    }
    return types_.emplace_back(kind, bases_[std::to_underlying(kind)]++);
}

void TypeGraph::finish_registration() {
    enums.metadata.set_num(bases_[std::to_underlying(LanguageKeyword::enum_)]);

    std::uint32_t offset{};
    for (auto& base : bases_) {
        auto const count{base};
        base = offset;
        offset += count;
    }
    names_.resize(types_.size());
    bit_widths_.resize(types_.size());
}

auto TypeGraph::index(TypeId const id) const -> std::uint32_t {
    assert(is_valid(id));
    auto const row{bases_[std::to_underlying(id.kind())] + id.index()};
    assert(row < slot_count());
    return row;
}

auto TypeGraph::name(TypeId const id) const -> StringId {
    return names_[index(id)];
}

}
