#include <lispb/record_fields.h>

#include "schema_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <format>
#include <optional>
#include <set>
#include <vector>

namespace lispb {

auto scheme_field_name(Strings const& strings, StringId name) -> std::string {
    std::string key{strings.view(name)};
    std::ranges::replace(key, '_', '-');
    return key;
}

auto scheme_default(TypeGraph const& graph, RecordMemberId field) -> SchemaInitializer {
    auto const& records{graph.records};
    auto const value{records.member_initializer[field]};
    if (value.kind == InitializerKind::target) {
        return {};
    }

    if (value.kind == InitializerKind::type_default) {
        auto const ref{records.member_type[field]};
        if (ref.type.kind() == LanguageKeyword::external_type && ref.plain()) {
            return graph.external_defaults[ref.type];
        }
    }

    return value;
}

auto allows_none(Strings const& strings, SemanticModel const& semantic, SchemaInitializer value)
    -> bool {
    return value.kind == InitializerKind::target &&
           strings.view(semantic.initializers.texts[value.index]) == ":none";
}

auto needs_construction(Records const& records, RecordArgument const& argument) -> bool {
    return argument.kind != ArgumentKind::excluded && !argument.storage.value &&
           records.member_initializer[argument.member].kind == InitializerKind::absent;
}

auto needs_reader(Records const& records, TypeId record) -> bool {
    return std::ranges::any_of(records.arguments(record), [&](RecordArgument const& argument) {
        return argument.kind != ArgumentKind::excluded &&
               (needs_construction(records, argument) || argument.allows_none ||
                records.member_s7[argument.member].needs_check());
    });
}

auto SchemaAnalyzer::resolve_record(TypeId record) -> DiagnosticId {
    auto const& records{graph.records};
    auto const record_name{diagnostics.strings().view(graph.name(record))};

    std::set<SignedMagnitude> keys;
    std::vector<RecordFieldPath> fields;
    std::optional<StringId> duplicate;
    auto append = [&](RecordFieldPath path) {
        auto const name{records.member_name[path.member]};
        if (std::ranges::contains(fields, name, [&](RecordFieldPath prior) {
                return records.member_name[prior.member];
            })) {
            duplicate = name;
        }

        fields.push_back(path);
    };

    for (auto const member : records.members(record)) {
        auto const start{records.member_ranges[record].offset};
        auto const previous{std::span{records.member_name}.subspan(
            start, Records::MemberIndexing::offset(member) - start)};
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
            auto const type{records.accessor_enum[record]};
            if (type.kind() != LanguageKeyword::enum_) {
                return diagnostics.add<DiagnosticKind::enum_accessor_requires_a_declared_enum>({},
                                                                                               ctx);
            }

            auto const& enums{graph.enums};
            auto const values{enums.values(type)};
            auto const it{std::ranges::find(
                values, key, [&](EnumeratorId id) { return enums.enumerator_name[id]; })};
            auto const name{diagnostics.strings().view(key)};
            if (it == values.end()) {
                return diagnostics.add<DiagnosticKind::unknown_accessor_enumerator>({}, ctx, name);
            }

            auto const enumerator{*it};
            if (!keys.insert(enums.enumerator_code[enumerator]).second) {
                return diagnostics.add<DiagnosticKind::duplicate_enum_accessor_key>({}, ctx, name);
            }
        }

        if (records.member_visibility[member] == lispb::MemberVisibility::named) {
            append({{}, member});
            continue;
        }

        auto const nested{ref.type};
        if (records.packed[record] || !ref.plain() ||
            nested.kind() != lispb::LanguageKeyword::record || !records.packed[nested]) {
            return diagnostics.add<
                DiagnosticKind::record_field_inline_members_requires_a_single_packed_record_value>(
                {}, record_name, diagnostics.strings().view(records.member_name[member]));
        }

        for (auto const leaf : records.members(nested)) {
            append({member, leaf});
        }
    }

    if (duplicate) {
        return diagnostics.add<DiagnosticKind::record_has_ambiguous_field>(
            {}, record_name, diagnostics.strings().view(*duplicate));
    }

    return records.s7_projection[record] ? resolve_record_arguments(record, fields)
                                         : DiagnosticId{};
}

auto SchemaAnalyzer::resolve_record_arguments(TypeId record,
                                              std::span<RecordFieldPath const> fields)
    -> DiagnosticId {
    auto& records{graph.records};
    auto const constructor{constructor_forms[record]};
    auto const positional{records.s7_projection[record]->positional != 0};
    auto const name{declaration_name(record)};
    auto const arguments{constructor.value ? forms.children(constructor).subspan(1)
                                           : std::span<FormId const>{}};
    auto const all{arguments.size() == 1 && forms.is_bare(tokens, arguments.front()) &&
                   tokens.keyword(forms.token(arguments.front())) == LanguageKeyword::all};
    std::vector<bool> selected(fields.size(), all);

    if (!all) {
        for (auto form : arguments) {
            using Result = DiagnosticId;
            auto const span{forms.token_span(tokens, form)};
            auto const key{symbol(form, "constructor argument")};
            RETURN_IF_ERROR(key);
            auto const argument{*key};
            auto const found{std::ranges::find(fields, argument, [&](RecordFieldPath path) {
                return records.member_name[path.member];
            })};
            auto const unknown{found == fields.end()};
            if (unknown || records.member_s7[found->member].flags.exclude()) {
                return diagnostics.add<DiagnosticKind::record_has_constructor_argument>(
                    span,
                    name,
                    unknown ? "unknown" : "excluded",
                    diagnostics.strings().view(argument));
            }

            auto const index{static_cast<std::size_t>(found - fields.begin())};
            if (selected[index]) {
                return diagnostics.add<DiagnosticKind::duplicate_constructor_argument>(span);
            }

            selected[index] = true;
        }
    }

    auto& result{records.argument_values};
    auto const start{result.size()};
    auto const count{fields.size()};

    for (std::size_t position{}; position < count; ++position) {
        auto const path{fields[position]};
        auto const member{path.member};
        if (records.member_s7[member].flags.exclude()) {
            // Direct fields retain their aggregate index even without a serialized slot.
            result.push_back({path, {}, ArgumentKind::excluded});
            continue;
        }

        auto const field{records.member_name[member]};
        if (path.storage.value) {
            auto const occurrence{records.member_type[member]};
            if (!occurrence.plain() || occurrence.type != TypeId::boolean()) {
                return diagnostics.add<DiagnosticKind::packed_s7_member_must_be_a_single_boolean>(
                    {}, std::format("Record '{}'", name), diagnostics.strings().view(field));
            }
        }

        auto const value{scheme_default(graph, member)};
        if (records.member_initializer[member].kind == InitializerKind::type_default &&
            (value.kind == InitializerKind::type_default ||
             value.kind == InitializerKind::absent)) {
            return diagnostics.add<DiagnosticKind::missing_s7_default>(
                {},
                name,
                diagnostics.strings().view(field),
                diagnostics.strings().view(graph.name(records.member_type.type(member))));
        }

        auto const required{!constructor.value ? positional || value.kind == InitializerKind::absent
                                               : selected[position]};
        if (!required && positional) {
            return diagnostics
                .add<DiagnosticKind::record_positional_constructor_must_require_every_field>({},
                                                                                             name);
        }

        if (!required && value.kind == InitializerKind::absent) {
            return diagnostics.add<DiagnosticKind::record_optional_field_has_no_default>(
                {}, name, diagnostics.strings().view(field));
        }

        result.push_back({path, value, required ? ArgumentKind::required : ArgumentKind::optional});

        result.back().allows_none = allows_none(diagnostics.strings(), semantic, value);
    }

    records.argument_ranges[record] = declaration_range(start, result.size());
    return {};
}
}
