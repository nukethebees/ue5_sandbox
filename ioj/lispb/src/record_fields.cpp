#include <lispb/schema/record_fields.h>

#include "schema_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <set>
#include <utility>

namespace lispb {

auto SchemaAnalyzer::resolve_record(TypeId record) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const& children{graph.children};
    auto const& records{graph.records};
    auto const record_name{diagnostics.strings().view(graph.name(record))};

    auto& result{graph.records.fields[record]};
    std::optional<StringId> duplicate;
    auto append = [&](RecordFieldPath path) {
        auto const name{children.name[path.member]};
        if (!result.by_name.emplace(name, result.ordered.size()).second) {
            duplicate = name;
        }

        result.ordered.push_back(path);
    };

    std::map<TypeId, std::set<SignedMagnitude>> keys;
    std::set<EnumeratorId> unresolved;

    for (auto const member : records.members[record]) {
        if (!result.direct.insert(children.name[member]).second) {
            return diagnostics.add<DiagnosticKind::record_has_ambiguous_field>(
                {}, record_name, diagnostics.strings().view(children.name[member]));
        }

        auto const ref{children.type[member]};
        if (graph.type(ref) == TypeId::boolean() &&
            graph.type_refs.form[ref] == LanguageKeyword::value) {
            auto const kind{children.initializer[member].kind};
            if (kind != InitializerKind::absent && kind != InitializerKind::boolean &&
                kind != InitializerKind::type_default && kind != InitializerKind::target) {
                return diagnostics.add<DiagnosticKind::requires_a_boolean_initializer>(
                    {}, str(children.name[member]));
            }
        }
        RETURN_IF_ERROR(relationship(children.relationship[member], "Child occurrence"));
        if (auto const occurrence{children.enum_accessor[member]}; is_valid(occurrence)) {
            auto const key{accessor_keys.at(member)};
            auto const ctx{std::format("Record '{}' member '{}'",
                                       record_name,
                                       diagnostics.strings().view(children.name[member]))};
            auto const type{graph.type(occurrence)};
            if (type.kind() != LanguageKeyword::enum_) {
                return diagnostics.add<DiagnosticKind::enum_accessor_requires_a_declared_enum>({},
                                                                                               ctx);
            }

            auto const& domains{graph.enum_domains()};

            auto const& names{domains.indices[type].by_name};
            auto const it{names.find(key)};
            auto const name{diagnostics.strings().view(key)};
            if (it == names.end()) {
                return diagnostics.add<DiagnosticKind::unknown_accessor_enumerator>({}, ctx, name);
            }

            auto const code{domains.code(type, it->second)};
            auto const enumerator{graph.enums.values[type][it->second]};
            if (code ? !keys[type].insert(*code).second : !unresolved.insert(enumerator).second) {
                return diagnostics.add<DiagnosticKind::duplicate_enum_accessor_key>({}, ctx, name);
            }

            auto& group{
                result.accessors.try_emplace(type, AccessorGroup{occurrence, {}}).first->second};
            group.fields.push_back({member, enumerator, result.direct.size() - 1});
        }

        if (children.member_visibility[member] == lispb::MemberVisibility::named) {
            append({{}, member});
            continue;
        }

        auto const nested{graph.type(ref)};
        if (records.packed[record] || children.count[member] || !graph.type_refs.plain(ref) ||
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

    return records.s7_projection[record] ? resolve_record_arguments(record) : DiagnosticId{};
}

auto SchemaAnalyzer::resolve_record_arguments(TypeId record) -> DiagnosticId {
    auto& records{graph.records};
    auto const& fields{records.fields[record]};
    auto& reader{records.readers[record]};
    auto const& members{graph.children};
    auto const& policy{constructors[record]};
    auto const positional{records.s7_projection[record]->positional != 0};
    auto const name{diagnostics.strings().view(graph.name(record))};

    std::vector<bool> selected(fields.ordered.size());

    for (auto const& [argument, span] : policy.arguments) {
        auto const found{fields.by_name.find(argument)};
        auto const unknown{found == fields.by_name.end()};
        if (unknown || members.s7[fields.ordered[found->second].member].flags.exclude()) {
            return diagnostics.add<DiagnosticKind::record_has_constructor_argument>(
                span, name, unknown ? "unknown" : "excluded", diagnostics.strings().view(argument));
        }

        if (selected[found->second]) {
            return diagnostics.add<DiagnosticKind::duplicate_constructor_argument>(span);
        }

        selected[found->second] = true;
    }

    auto& result{records.arguments[record]};
    reader.projected = records.packed[record];
    auto const count{fields.ordered.size()};

    for (std::size_t position{}; position < count; ++position) {
        auto const path{fields.ordered[position]};
        auto const member{path.member};
        if (members.s7[member].flags.exclude()) {
            if (!records.packed[record] && !path.storage.value) {
                // Direct fields retain their aggregate index even without a serialized slot.
                result.push_back({path, {}, ArgumentKind::excluded, {}});
            }
            continue;
        }

        auto const field{members.name[member]};
        if (records.packed[record] || path.storage.value) {
            auto const occurrence{members.type[member]};
            if (members.count[member] || !graph.type_refs.plain(occurrence) ||
                graph.type(occurrence) != TypeId::boolean()) {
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
            auto const target{graph.type(reference)};
            if (target.kind() == LanguageKeyword::external_type &&
                graph.type_refs.plain(reference)) {
                value = graph.external_defaults.at(target);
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
        argument.direct = !path.storage.value && !records.packed[record];
        argument.allows_none =
            value.kind == InitializerKind::target &&
            diagnostics.strings().view(graph.initializers.texts[value.index]) == ":none";
        argument.requires_construction =
            argument.direct && members.initializer[member].kind == InitializerKind::absent;

        auto const& rule{members.s7[member]};
        argument.checked = rule.flags.nonzero() || rule.flags.positive() ||
                           rule.flags.nonnegative() || rule.flags.finite() ||
                           rule.flags.nonempty() || rule.minimum.kind != BoundKind::absent ||
                           rule.maximum.kind != BoundKind::absent;

        reader.projected |= !argument.direct;
        reader.construct |= argument.requires_construction;
        reader.allows_none |= argument.allows_none;

        if (argument.checked) {
            reader.checked.push_back(result.size() - 1);
        }
    }

    return {};
}

auto SchemaAnalyzer::bind_exports() -> DiagnosticId {
    using Result = DiagnosticId;
    for (auto module : graph.modules) {
        if (module.kind() != LanguageKeyword::export_cpp) {
            continue;
        }
        for (auto type : graph.output_groups.declarations[module]) {
            if (type.kind() == LanguageKeyword::table) {
                for (auto methods : {graph.soas.functions[type],
                                     graph.soas.const_view_functions[type],
                                     graph.soas.mutable_view_functions[type]}) {
                    for (auto method : methods) {
                        RETURN_IF_ERROR(resolve_soa_body(type, method));
                    }
                }
            }
            auto const it{pending_groups.find(type)};
            if (it == pending_groups.end()) {
                continue;
            }
            for (auto const& group : it->second) {
                auto& resolved{graph.records.groups[type].emplace_back()};
                resolved.name = group.name;
                for (auto name : group.members) {
                    auto const path{graph.records.fields[type].find(name)};
                    if (!path) {
                        return diagnostics.add<DiagnosticKind::record_group_names_unknown_field>(
                            {}, str(group.name), str(name));
                    }
                    if (std::ranges::contains(
                            resolved.members, path->member, &RecordFieldPath::member)) {
                        return diagnostics.add<DiagnosticKind::record_group_repeats_field>(
                            {}, str(group.name), str(name));
                    }
                    resolved.members.push_back(*path);
                }
            }
        }
    }
    return {};
}
}
