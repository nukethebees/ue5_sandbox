#include <lispb/schema/record_fields.h>

#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/layout_kind.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <stdexcept>

namespace lispb::schema {

auto record_fields(TypeGraph const& graph,
                   codegen::ModuleHandle module,
                   codegen::DeclarationHandle record) -> std::vector<RecordFieldPath> {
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
        if (children.kind[member] == codegen::ChildOccurrenceKind::reserved) {
            continue;
        }
        if (children.member_visibility[member] == codegen::MemberVisibility::named) {
            append({{}, member, module});
            continue;
        }

        auto const occurrence{graph.resolved(module, children.type[member])};
        auto const& occurrences{graph.occurrences()};
        auto const type{occurrences.type[occurrence]};
        auto const nested{graph.source_declaration(type)};
        if (records.layout[record] != codegen::LayoutKind::native || children.count[member] ||
            !occurrences.contains_value(occurrence) ||
            occurrences.physical_flags[occurrence].cv_qualified() || !nested.value ||
            nested.kind() != codegen::DeclarationKind::record ||
            records.layout[nested] != codegen::LayoutKind::packed) {
            throw std::invalid_argument{
                std::format("Record '{}' field '{}': inline-members requires a single packed "
                            "record value inside a native record",
                            record_name,
                            graph.strings().view(children.name[member]))};
        }

        auto const nested_module{graph.module(type)};
        for (auto const leaf : store.items(records.members[nested])) {
            if (children.kind[leaf] != codegen::ChildOccurrenceKind::reserved) {
                append({member, leaf, nested_module});
            }
        }
    }
    std::ranges::sort(names);
    if (auto const duplicate{std::ranges::adjacent_find(names)}; duplicate != names.end()) {
        throw std::invalid_argument{std::format(
            "Record '{}' has ambiguous field '{}'", record_name, graph.strings().view(*duplicate))};
    }
    return result;
}

auto record_group_fields(TypeGraph const& graph,
                         codegen::ModuleHandle module,
                         codegen::DeclarationHandle record,
                         codegen::RecordGroup const& group) -> std::vector<RecordFieldPath> {
    auto const& store{graph.declarations()};
    auto const fields{record_fields(graph, module, record)};
    auto const group_name{graph.strings().view(group.name)};
    std::vector<RecordFieldPath> result;
    for (auto const name : store.items(group.members)) {
        auto const found{std::ranges::find(fields, name, [&](auto const& path) {
            return store.child_occurrences.name[path.member];
        })};
        if (found == fields.end()) {
            throw std::invalid_argument{std::format("Record group '{}' names unknown field '{}'",
                                                    group_name,
                                                    graph.strings().view(name))};
        }
        if (std::ranges::contains(result, found->member, &RecordFieldPath::member)) {
            throw std::invalid_argument{std::format(
                "Record group '{}' repeats field '{}'", group_name, graph.strings().view(name))};
        }
        result.push_back(*found);
    }
    return result;
}

}
