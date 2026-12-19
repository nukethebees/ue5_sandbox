#include <lispb/record_fields.h>

#include "schema_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/s7_projection.h>
#include <lispb/schema_indices.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <format>
#include <set>
#include <span>

namespace lispb {

auto scheme_field_name(Strings const& strings, StringId name) -> std::string {
    std::string key{strings.view(name)};
    std::ranges::replace(key, '_', '-');
    return key;
}

auto scheme_default(TypeGraph const& graph, std::uint32_t field) -> SchemaInitializer {
    auto const& records{graph.records};
    auto const value{records.member_initializer[field]};
    if (value.kind == InitializerKind::target) {
        return {};
    }

    if (value.kind == InitializerKind::type_default) {
        auto const ref{records.member_type[field]};
        if (ref.type.kind() == LanguageKeyword::external_type && ref.plain()) {
            auto const external{graph.external_defaults[ref.type.index()]};
            if (external.kind != InitializerKind::absent) {
                return external;
            }
        }
    }

    return value;
}

auto allows_none(Strings const& strings, SemanticModel const& semantic, SchemaInitializer value)
    -> bool {
    return value.kind == InitializerKind::target &&
           strings.view(semantic.initializers.texts[value.index]) == ":none";
}

auto required_field(S7Projection const& projection, StringId name, SchemaInitializer value)
    -> bool {
    if (projection.constructor_mode == ConstructorMode::inferred) {
        return projection.positional || value.kind == InitializerKind::absent;
    }

    return projection.constructor_mode == ConstructorMode::all ||
           std::ranges::contains(projection.constructor_names, name);
}

auto needs_construction(Records const& records, std::uint32_t member) -> bool {
    return !records.member_s7[member].flags.exclude() &&
           records.member_initializer[member].kind == InitializerKind::absent;
}

auto SchemaAnalyzer::resolve_record(TypeId record) -> DiagnosticId {
    auto const& records{graph.records};
    auto const row{record.index()};
    auto const record_name{diagnostics.strings().view(graph.name(record))};

    std::set<SignedMagnitude> keys;

    auto const start{records.member_ranges[row].start()};
    for (auto const member : records.members(record)) {
        auto const previous{std::span{records.member_name}.subspan(start, member - start)};
        if (std::ranges::contains(previous, records.member_name[member])) {
            return diagnostics.add<DiagnosticKind::record_has_ambiguous_field>(
                {}, record_name, diagnostics.strings().view(records.member_name[member]));
        }

        auto const ref{records.member_type[member]};
        if (ref.type == TypeId::boolean() && ref.by_value()) {
            auto const kind{records.member_initializer[member].kind};
            if (kind != InitializerKind::absent && kind != InitializerKind::boolean &&
                kind != InitializerKind::type_default && kind != InitializerKind::target) {
                return diagnostics.add<DiagnosticKind::requires_a_boolean_initializer>(
                    {}, str(records.member_name[member]));
            }
        }

        if (auto const key{records.member_accessor_key[member]}; key.value) {
            auto const ctx{std::format("Record '{}' member '{}'",
                                       record_name,
                                       diagnostics.strings().view(records.member_name[member]))};
            auto const type{records.accessor_enum[row]};
            if (type.kind() != LanguageKeyword::enum_) {
                return diagnostics.add<DiagnosticKind::enum_accessor_requires_a_declared_enum>({},
                                                                                               ctx);
            }

            auto const& enums{graph.enums};
            auto const values{enums.values(type)};
            auto const it{std::ranges::find(
                values, key, [&](std::uint32_t id) { return enums.enumerator_name[id]; })};
            auto const name{diagnostics.strings().view(key)};
            if (it == values.end()) {
                return diagnostics.add<DiagnosticKind::unknown_accessor_enumerator>({}, ctx, name);
            }

            auto const enumerator{*it};
            if (!keys.insert(enums.enumerator_code[enumerator]).second) {
                return diagnostics.add<DiagnosticKind::duplicate_enum_accessor_key>({}, ctx, name);
            }
        }
    }

    return records.s7_projection[row] ? validate_projection(record) : DiagnosticId{};
}

auto SchemaAnalyzer::analyze_constructor(TypeId record, FormId constructor) -> DiagnosticId {
    using Result = DiagnosticId;
    auto& records{graph.records};
    auto& projection{*records.s7_projection[record.index()]};
    auto const arguments{forms.children(constructor).subspan(1)};
    if (arguments.size() == 1 &&
        forms.head_keyword(tokens, arguments.front()) == LanguageKeyword::quote) {
        auto const quoted{forms.children(arguments.front())};
        if (quoted.size() == 2 && forms.is_bare(tokens, quoted[1]) &&
            tokens.keyword(forms.token(quoted[1])) == LanguageKeyword::all) {
            projection.constructor_mode = ConstructorMode::all;
            return {};
        }
    }

    projection.constructor_mode = ConstructorMode::named;
    auto const members{records.members(record)};
    for (auto const form : arguments) {
        auto const span{forms.token_span(tokens, form)};
        auto const key{symbol(form, "constructor argument")};
        RETURN_IF_ERROR(key);

        auto const member{std::ranges::find(
            members, *key, [&](std::uint32_t id) { return records.member_name[id]; })};
        if (member == members.end() || records.member_s7[*member].flags.exclude()) {
            return diagnostics.add<DiagnosticKind::record_has_constructor_argument>(
                span,
                declaration_name(record),
                member == members.end() ? "unknown" : "excluded",
                str(*key));
        }

        if (std::ranges::contains(projection.constructor_names, *key)) {
            return diagnostics.add<DiagnosticKind::duplicate_constructor_argument>(span);
        }

        projection.constructor_names.push_back(*key);
    }

    return {};
}

auto SchemaAnalyzer::validate_projection(TypeId record) -> DiagnosticId {
    auto const& records{graph.records};
    auto const& projection{*records.s7_projection[record.index()]};
    auto const name{declaration_name(record)};

    for (auto const member : records.members(record)) {
        if (records.member_s7[member].flags.exclude()) {
            continue;
        }

        auto const key{records.member_name[member]};
        auto const value{scheme_default(graph, member)};
        if (value.kind == InitializerKind::type_default) {
            return diagnostics.add<DiagnosticKind::missing_s7_default>(
                {}, name, str(key), str(graph.name(records.member_type.type(member))));
        }

        if (required_field(projection, key, value)) {
            continue;
        }

        if (projection.positional) {
            return diagnostics
                .add<DiagnosticKind::record_positional_constructor_must_require_every_field>({},
                                                                                             name);
        }

        if (value.kind == InitializerKind::absent) {
            return diagnostics.add<DiagnosticKind::record_optional_field_has_no_default>(
                {}, name, str(key));
        }
    }

    return {};
}
}
