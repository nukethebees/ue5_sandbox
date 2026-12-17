#include <lispb/schema/record_fields.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <set>
#include <utility>

namespace lispb::schema {

auto record_fields(Diagnostics& diagnostics,
                   TypeGraph const& graph,
                   lispb::ModuleHandle module,
                   lispb::DeclarationHandle record) -> ErrorOr<RecordFields> {
    using Result = ErrorOr<RecordFields>;

    auto const& store{graph.declarations()};
    auto const& children{store.child_occurrences};
    auto const& records{store.records};
    auto const record_name{graph.strings().view(records.name[record])};
    RecordFields result;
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
    for (auto const member : store.items(records.members[record])) {
        if (!result.direct.insert(children.name[member]).second) {
            return err<Result>(diagnostics.add<DiagnosticKind::record_has_ambiguous_field>(
                {}, record_name, graph.strings().view(children.name[member])));
        }
        if (auto const key{children.enum_accessor[member]}) {
            auto const ctx{std::format("Record '{}' member '{}'",
                                       record_name,
                                       graph.strings().view(children.name[member]))};
            auto const occurrence{graph.resolved(module, key->enumeration)};
            auto const type{graph.occurrences().type[occurrence]};
            if (graph.definition(type).kind() != TypeDefinitionKind::enumeration) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::enum_accessor_requires_a_declared_enum>({},
                                                                                            ctx));
            }
            auto const& domains{graph.enum_domains()};
            auto const domain{domains.find(graph.source_declaration(type))};
            auto const& names{domains.indices[domain].by_name};
            auto const it{names.find(key->enumerator)};
            auto const name{graph.strings().view(key->enumerator)};
            if (it == names.end()) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::unknown_accessor_enumerator>({}, ctx, name));
            }
            auto const code{domains.code(domain, it->second)};
            auto const enumerator{domains.values(domain)[it->second]};
            if (code ? !keys[type].insert(*code).second : !unresolved.insert(enumerator).second) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::duplicate_enum_accessor_key>({}, ctx, name));
            }
            auto& group{
                result.accessors.try_emplace(type, AccessorGroup{occurrence, {}}).first->second};
            group.fields.push_back({member, enumerator, result.direct.size() - 1});
        }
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
            return err<Result>(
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
    if (duplicate) {
        return err<Result>(diagnostics.add<DiagnosticKind::record_has_ambiguous_field>(
            {}, record_name, graph.strings().view(*duplicate)));
    }
    return ok<Result>(std::move(result));
}

auto resolve_record_arguments(ReaderRequirements& reader,
                              Diagnostics& diagnostics,
                              TypeGraph const& graph,
                              TypeRegistry const& types,
                              RecordFields const& fields,
                              DeclarationHandle record) -> ErrorOr<std::vector<RecordArgument>> {
    using Result = ErrorOr<std::vector<RecordArgument>>;

    auto const& store{graph.declarations()};
    auto const& records{store.records};
    auto const& members{store.child_occurrences};
    auto const& policy{records.constructor[record]};
    auto const positional{records.s7_projection[record]->positional != 0};
    auto const arguments{store.items(policy.arguments)};
    auto const name{graph.strings().view(records.name[record])};
    std::vector<bool> selected(fields.ordered.size());
    for (auto argument : arguments) {
        auto const found{fields.by_name.find(argument)};
        auto const unknown{found == fields.by_name.end()};
        if (unknown || members.s7[fields.ordered[found->second].member].flags.exclude()) {
            return err<Result>(diagnostics.add<DiagnosticKind::record_has_constructor_argument>(
                {}, name, unknown ? "unknown" : "excluded", graph.strings().view(argument)));
        }
        if (selected[found->second]) {
            return err<Result>(diagnostics.add<DiagnosticKind::duplicate_constructor_argument>({}));
        }
        selected[found->second] = true;
    }

    std::vector<RecordArgument> result;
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
            auto const occurrence{graph.resolved(path.module, members.type[member])};
            if (members.count[member] ||
                types.cpp_types.spelling(graph.occurrences().cpp_type[occurrence]) != "bool") {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::packed_s7_member_must_be_a_single_boolean>(
                        {}, std::format("Record '{}'", name), graph.strings().view(field)));
            }
        }
        std::string key{graph.strings().view(field)};
        std::ranges::replace(key, '_', '-');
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
                return err<Result>(diagnostics.add<DiagnosticKind::missing_registered_s7_default>(
                    {},
                    name,
                    graph.strings().view(field),
                    graph.strings().view(store.type_refs.name[reference])));
            }
        }

        auto const required{policy.mode == ConstructorMode::inferred
                                ? positional || value.kind == InitializerKind::absent
                                : policy.mode == ConstructorMode::all || selected[position]};
        if (!required && positional) {
            return err<Result>(
                diagnostics
                    .add<DiagnosticKind::record_positional_constructor_must_require_every_field>(
                        {}, name));
        }
        if (!required && value.kind == InitializerKind::absent) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::record_optional_field_has_no_default>(
                    {}, name, graph.strings().view(field)));
        }
        result.push_back({path,
                          value,
                          required ? ArgumentKind::required : ArgumentKind::optional,
                          std::move(key)});
        auto& argument{result.back()};
        argument.direct = !path.storage.value && !records.packed[record];
        argument.allows_none =
            value.kind == InitializerKind::target &&
            graph.strings().view(store.initializers.texts[value.index]) == ":none";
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
    return ok<Result>(std::move(result));
}

auto record_group_fields(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         RecordFields const& fields,
                         lispb::RecordGroup const& group) -> ErrorOr<std::vector<GroupFieldPath>> {
    using Result = ErrorOr<std::vector<GroupFieldPath>>;

    auto const& store{graph.declarations()};
    auto const group_name{graph.strings().view(group.name)};
    std::vector<GroupFieldPath> result;
    for (auto const name : store.items(group.members)) {
        auto const found{fields.find(name)};
        if (!found) {
            return err<Result>(diagnostics.add<DiagnosticKind::record_group_names_unknown_field>(
                {}, group_name, graph.strings().view(name)));
        }
        if (std::ranges::contains(result, found->member, &RecordFieldPath::member)) {
            return err<Result>(diagnostics.add<DiagnosticKind::record_group_repeats_field>(
                {}, group_name, graph.strings().view(name)));
        }
        result.push_back({*found, {}, {}});
    }
    return ok<Result>(std::move(result));
}

}
