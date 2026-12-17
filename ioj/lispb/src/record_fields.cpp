#include <lispb/schema/record_fields.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <utility>

namespace lispb::schema {

auto record_fields(Diagnostics& diagnostics,
                   TypeGraph const& graph,
                   lispb::ModuleHandle module,
                   lispb::DeclarationHandle record) -> ErrorOr<std::vector<RecordFieldPath>> {
    using Result = ErrorOr<std::vector<RecordFieldPath>>;

    auto const& store{graph.declarations()};
    auto const& children{store.child_occurrences};
    auto const& records{store.records};
    auto const record_name{graph.strings().view(records.name[record])};
    std::vector<StringId> names;
    std::vector<RecordFieldPath> result;
    auto append = [&](RecordFieldPath path) {
        names.push_back(children.name[path.member]);
        result.push_back(path);
    };

    for (auto const member : store.items(records.members[record])) {
        if (children.member_visibility[member] == lispb::MemberVisibility::named) {
            append({{}, member, module});
            continue;
        }

        auto const occurrence{graph.resolved(module, children.type[member])};
        auto const& occurrences{graph.occurrences()};
        auto const type{occurrences.type[occurrence]};
        auto const nested{graph.source_declaration(type)};
        if (records.packed[record] || children.count[member] ||
            !occurrences.contains_value(occurrence) ||
            occurrences.physical_flags[occurrence].cv_qualified() || !nested.value ||
            nested.kind() != lispb::LanguageKeyword::record || !records.packed[nested]) {
            return ioj::err<Result>(
                diagnostics
                    .add<DiagnosticKind::
                             record_field_inline_members_requires_a_single_packed_record_value>(
                        {}, record_name, graph.strings().view(children.name[member])));
        }

        auto const nested_module{graph.module(type)};
        for (auto const leaf : store.items(records.members[nested])) {
            append({member, leaf, nested_module});
        }
    }
    std::ranges::sort(names);
    if (auto const duplicate{std::ranges::adjacent_find(names)}; duplicate != names.end()) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::record_has_ambiguous_field>(
            {}, record_name, graph.strings().view(*duplicate)));
    }
    return ioj::ok<Result>(std::move(result));
}

auto scheme_field_name(TypeGraph const& graph, lispb::ChildOccurrenceId member) -> std::string {
    std::string name{graph.strings().view(graph.declarations().child_occurrences.name[member])};
    std::ranges::replace(name, '_', '-');
    return name;
}

auto resolve_record_arguments(Diagnostics& diagnostics,
                              TypeGraph const& graph,
                              TypeRegistry const& types,
                              ModuleHandle module,
                              DeclarationHandle record) -> ErrorOr<std::vector<RecordArgument>> {
    using Result = ErrorOr<std::vector<RecordArgument>>;

    auto const& store{graph.declarations()};
    auto const& records{store.records};
    auto const& members{store.child_occurrences};
    auto fields_result{record_fields(diagnostics, graph, module, record)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    auto const& policy{records.constructor[record]};
    auto const positional{records.s7_projection[record]->positional != 0};
    auto const arguments{store.items(policy.arguments)};
    auto const name{graph.strings().view(records.name[record])};
    for (auto const argument : arguments) {
        auto const found{std::ranges::find(
            fields, argument, [&](auto path) { return members.name[path.member]; })};
        if (found == fields.end() || members.s7[found->member].flags.exclude()) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::record_has_constructor_argument>(
                    {},
                    name,
                    found == fields.end() ? "unknown" : "excluded",
                    graph.strings().view(argument)));
        }
    }

    std::vector<RecordArgument> result;
    for (auto const path : fields) {
        auto const member{path.member};
        if (members.s7[member].flags.exclude()) {
            if (!records.packed[record] && !path.storage.value) {
                // Direct fields retain their aggregate index even without a serialized slot.
                result.push_back({path, {}, ArgumentKind::excluded});
            }
            continue;
        }

        auto const field{members.name[member]};
        auto value{members.initializer[member]};
        if (value.kind == InitializerKind::target) {
            value = {};
        } else if (value.kind == InitializerKind::type_default) {
            auto const reference{members.type[member]};
            auto const* logical{store.type_refs.logical(reference)};
            auto const registered{logical ? types.find(logical->spelling) : std::nullopt};
            if (registered && !store.type_refs.nested[reference] &&
                !store.type_refs.suffix[reference].value) {
                value = types.registered.s7_defaults[types.registered.index(*registered)];
            }
            if (value.kind == InitializerKind::type_default ||
                value.kind == InitializerKind::absent) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::record_field_has_no_registered_s7_default_for>(
                        {},
                        name,
                        graph.strings().view(field),
                        graph.strings().view(store.type_refs.name[reference])));
            }
        }

        auto const required{policy.mode == ConstructorMode::inferred
                                ? positional || value.kind == InitializerKind::absent
                                : policy.mode == ConstructorMode::all ||
                                      std::ranges::contains(arguments, field)};
        if (!required && positional) {
            return ioj::err<Result>(
                diagnostics
                    .add<DiagnosticKind::record_positional_constructor_must_require_every_field>(
                        {}, name));
        }
        if (!required && value.kind == InitializerKind::absent) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::record_optional_field_has_no_default>(
                    {}, name, graph.strings().view(field)));
        }
        result.push_back({path, value, required ? ArgumentKind::required : ArgumentKind::optional});
    }
    return ioj::ok<Result>(std::move(result));
}

auto record_group_fields(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         lispb::ModuleHandle module,
                         lispb::DeclarationHandle record,
                         lispb::RecordGroup const& group) -> ErrorOr<std::vector<RecordFieldPath>> {
    using Result = ErrorOr<std::vector<RecordFieldPath>>;

    auto const& store{graph.declarations()};
    auto fields_result{record_fields(diagnostics, graph, module, record)};
    if (!fields_result) {
        return ioj::err<Result>(fields_result.error());
    }
    auto const fields{(*std::move(fields_result))};
    auto const group_name{graph.strings().view(group.name)};
    std::vector<RecordFieldPath> result;
    for (auto const name : store.items(group.members)) {
        auto const found{std::ranges::find(fields, name, [&](auto const& path) {
            return store.child_occurrences.name[path.member];
        })};
        if (found == fields.end()) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::record_group_names_unknown_field>(
                    {}, group_name, graph.strings().view(name)));
        }
        if (std::ranges::contains(result, found->member, &RecordFieldPath::member)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::record_group_repeats_field>(
                {}, group_name, graph.strings().view(name)));
        }
        result.push_back(*found);
    }
    return ioj::ok<Result>(std::move(result));
}

}
