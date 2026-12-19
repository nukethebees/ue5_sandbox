#include <lispb/record_fields.h>

#include "schema_analysis.h"

#include <lispb/child_occurrences.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <format>
#include <optional>
#include <set>
#include <utility>

namespace lispb {

auto SchemaAnalyzer::resolve_record(TypeId record) -> DiagnosticId {
    auto const& children{semantic.children};
    auto const& records{graph.records};
    auto const record_name{diagnostics.strings().view(graph.name(record))};

    std::set<StringId> direct;
    std::set<SignedMagnitude> keys;
    std::vector<RecordFieldPath> fields;
    std::set<StringId> names;
    std::optional<StringId> duplicate;
    auto append = [&](RecordFieldPath path) {
        auto const name{children.name[path.member]};
        if (!names.insert(name).second) {
            duplicate = name;
        }

        fields.push_back(path);
    };

    for (auto const member : records.members[record]) {
        if (!direct.insert(children.name[member]).second) {
            return diagnostics.add<DiagnosticKind::record_has_ambiguous_field>(
                {}, record_name, diagnostics.strings().view(children.name[member]));
        }

        auto const ref{children.type[member]};
        if (ref.type == TypeId::boolean() && ref.by_value()) {
            auto const kind{children.initializer[member].kind};
            if (kind != InitializerKind::absent && kind != InitializerKind::boolean &&
                kind != InitializerKind::type_default && kind != InitializerKind::target) {
                return diagnostics.add<DiagnosticKind::requires_a_boolean_initializer>(
                    {}, str(children.name[member]));
            }
        }

        if (auto const key{children.accessor_key[member]}; key.value) {
            auto const ctx{std::format("Record '{}' member '{}'",
                                       record_name,
                                       diagnostics.strings().view(children.name[member]))};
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

        if (children.member_visibility[member] == lispb::MemberVisibility::named) {
            append({{}, member});
            continue;
        }

        auto const nested{ref.type};
        if (records.packed[record] || !ref.plain() ||
            nested.kind() != lispb::LanguageKeyword::record || !records.packed[nested]) {
            return diagnostics.add<
                DiagnosticKind::record_field_inline_members_requires_a_single_packed_record_value>(
                {}, record_name, diagnostics.strings().view(children.name[member]));
        }

        for (auto const leaf : records.members[nested]) {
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
    auto& reader{records.readers[record]};
    auto const& members{semantic.children};
    auto const& policy{constructors[record]};
    auto const positional{records.s7_projection[record]->positional != 0};
    auto const name{diagnostics.strings().view(graph.name(record))};

    std::vector<bool> selected(fields.size());

    for (auto const& [argument, span] : policy.arguments) {
        auto const found{std::ranges::find(
            fields, argument, [&](RecordFieldPath path) { return members.name[path.member]; })};
        auto const unknown{found == fields.end()};
        if (unknown || members.s7[found->member].flags.exclude()) {
            return diagnostics.add<DiagnosticKind::record_has_constructor_argument>(
                span, name, unknown ? "unknown" : "excluded", diagnostics.strings().view(argument));
        }

        auto const index{static_cast<std::size_t>(found - fields.begin())};
        if (selected[index]) {
            return diagnostics.add<DiagnosticKind::duplicate_constructor_argument>(span);
        }

        selected[index] = true;
    }

    auto& result{records.arguments[record]};
    auto const count{fields.size()};

    for (std::size_t position{}; position < count; ++position) {
        auto const path{fields[position]};
        auto const member{path.member};
        if (members.s7[member].flags.exclude()) {
            // Direct fields retain their aggregate index even without a serialized slot.
            result.push_back({path, {}, ArgumentKind::excluded, {}});
            continue;
        }

        auto const field{members.name[member]};
        if (path.storage.value) {
            auto const occurrence{members.type[member]};
            if (!occurrence.plain() || occurrence.type != TypeId::boolean()) {
                return diagnostics.add<DiagnosticKind::packed_s7_member_must_be_a_single_boolean>(
                    {}, std::format("Record '{}'", name), diagnostics.strings().view(field));
            }
        }

        std::string key{diagnostics.strings().view(field)};
        std::ranges::replace(key, '_', '-');
        auto value{members.initializer[member]};
        if (value.kind == InitializerKind::target) {
            value = {};
        } else if (value.kind == InitializerKind::type_default) {
            auto const reference{members.type[member]};
            auto const target{reference.type};
            if (target.kind() == LanguageKeyword::external_type && reference.plain()) {
                value = graph.external_defaults[target];
            }

            if (value.kind == InitializerKind::type_default ||
                value.kind == InitializerKind::absent) {
                return diagnostics.add<DiagnosticKind::missing_s7_default>(
                    {},
                    name,
                    diagnostics.strings().view(field),
                    diagnostics.strings().view(graph.name(target)));
            }
        }

        auto const required{policy.mode == ConstructorMode::inferred
                                ? positional || value.kind == InitializerKind::absent
                                : policy.mode == ConstructorMode::all || selected[position]};
        if (!required && positional) {
            return diagnostics
                .add<DiagnosticKind::record_positional_constructor_must_require_every_field>({},
                                                                                             name);
        }

        if (!required && value.kind == InitializerKind::absent) {
            return diagnostics.add<DiagnosticKind::record_optional_field_has_no_default>(
                {}, name, diagnostics.strings().view(field));
        }

        result.push_back({path,
                          value,
                          required ? ArgumentKind::required : ArgumentKind::optional,
                          std::move(key)});

        auto& argument{result.back()};
        argument.direct = !path.storage.value;
        argument.allows_none =
            value.kind == InitializerKind::target &&
            diagnostics.strings().view(semantic.initializers.texts[value.index]) == ":none";

        auto const requires_construction{argument.direct && members.initializer[member].kind ==
                                                                InitializerKind::absent};
        reader.projected |= !argument.direct;
        reader.construct |= requires_construction;
        reader.allows_none |= argument.allows_none;

        auto const& rule{members.s7[member]};
        auto const checked{rule.flags.nonzero() || rule.flags.positive() ||
                           rule.flags.nonnegative() || rule.flags.finite() ||
                           rule.flags.nonempty() || rule.minimum.kind != BoundKind::absent ||
                           rule.maximum.kind != BoundKind::absent};
        if (checked) {
            reader.checked.push_back(result.size() - 1);
        }
    }

    return {};
}
}
