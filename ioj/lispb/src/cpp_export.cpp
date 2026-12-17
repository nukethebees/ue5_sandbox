#include "cpp_export.h"

#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/schema/declarations/module_settings_graph.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace lispb::cpp {
namespace {
using K = LanguageKeyword;

auto forward_kind(K kind) -> K {
    switch (kind) {
        case LanguageKeyword::facade:
            return lispb::LanguageKeyword::class_;
        case LanguageKeyword::table:
        case LanguageKeyword::record:
        case LanguageKeyword::tagged_union:
        case LanguageKeyword::integer_scalar:
            return lispb::LanguageKeyword::struct_;
        default:
            return K::none;
    }
}

auto check_complete(Diagnostics& diagnostics,
                    TypeGraph const& graph,
                    CppExport const& output,
                    lispb::detail::TypeDependencies const& required) -> DiagnosticId {
    using Result = DiagnosticId;
    std::vector<std::uint8_t> states(graph.slot_count());
    std::vector<TypeId> path;
    auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
        auto& state{states[graph.index(type)]};
        if (state == 2) {
            return {};
        }
        if (state == 1) {
            auto name = [&](TypeId id) { return diagnostics.strings().view(output.spelling(id)); };
            std::string message;
            for (auto it{std::ranges::find(path, type)}; it != path.end(); ++it) {
                message += name(*it);
                message += " -> ";
            }
            message += name(type);
            return diagnostics.add<DiagnosticKind::cpp_complete_definition_dependency_cycle>(
                {}, message);
        }

        state = 1;
        path.push_back(type);
        for (auto next : required.of(graph.index(type))) {
            RETURN_IF_ERROR(self(self, next));
        }

        path.pop_back();
        state = 2;
        return {};
    };

    for (auto type : graph.types()) {
        RETURN_IF_ERROR(visit(visit, type));
    }
    return {};
}
}

auto CppExport::resolve(Diagnostics& diagnostics, TypeGraph const& graph, CppTypes& types)
    -> DiagnosticId {
    using Result = DiagnosticId;
    auto const& refs{graph.type_refs};
    auto& strings{types.strings()};
    auto text = [&](StringId name) { return std::string{strings.view(name)}; };

    for (auto id : graph.types()) {
        representations.try_emplace(id);
    }
    representations.at(TypeId::boolean()) = {
        types.spelling_id(types.std.bool_), {}, {}, types.std.bool_};

    for (auto const& [id, mapping] : graph.mappings) {
        auto const name{text(mapping.spelling)};
        std::vector<TypeDependencyId> includes;
        if (mapping.header.value) {
            includes.push_back(types.dependency(name, text(mapping.header)));
        }

        if (auto integer{fixed_width_integer(name)}; integer && id.kind() == K::integer_scalar) {
            auto const domain{id};
            if (graph.integer_scalars.bit_width[domain].get() > bit_count(integer->type.width()) ||
                integer->type.is_signed() != (graph.integer_scalars.signedness[domain] != 0)) {
                return diagnostics
                    .add<DiagnosticKind::conflicting_scalar_descriptions_for_cpp_type>(mapping.span,
                                                                                       name);
            }
        }

        representations.at(id) = {mapping.spelling, {}, {}, types.intern(name, includes)};
    }

    std::map<ModuleHandle, StringId> headers;
    std::set<ModuleHandle> reader_modules;
    for (auto group : graph.modules) {
        if (group.kind() != K::export_cpp) {
            continue;
        }

        auto const settings{graph.module_settings(group)};
        auto const& modules{graph.module_settings_store};
        auto const scope{modules.namespace_name[settings].value_or(StringId{})};
        headers[group] = strings.intern(module_include_path(text(modules.header[settings])));
        forwards.try_emplace(group);
        for (auto id : graph.output_groups.declarations[group]) {
            auto name{graph.name(id)};
            if (scope.value) {
                name = strings.intern(std::format("{}::{}", text(scope), text(name)));
            }
            representations.at(id) = {name, scope, group, types.intern(text(name))};
            if (id.kind() == K::tagged_union || id.kind() == K::integer_scalar ||
                (id.kind() == K::record && graph.records.packed[id])) {
                packed.try_emplace(id);
            }
            if (id.kind() == K::record && graph.records.readers[id].needs_reader()) {
                reader_modules.insert(group);
            }
        }
    }

    uses.resize(refs.target.size());
    std::vector<lispb::detail::TypeDependencyEdge> edges;
    std::vector<lispb::detail::TypeDependencyEdge> complete;
    for (auto owner : graph.types()) {
        if (owner == TypeId::boolean() || owner.kind() == K::external_type ||
            owner.kind() == K::floating_point) {
            continue;
        }

        auto const group{module(owner)};
        auto const row{graph.index(owner)};
        enum class Use { ordinary, member, relation, encoded, declaration, definition, complete };
        auto bind =
            [&](TypeRefId ref, std::string_view label, Use use = Use::ordinary) -> DiagnosticId {
            auto const target{graph.type(ref)};
            auto const& rep{representations.at(target)};
            auto const function{use == Use::declaration || use == Use::definition ||
                                use == Use::complete};
            auto const signature{owner.kind() == K::record && function};
            auto const relation{use == Use::relation};
            auto const nested{owner.kind() == K::table && use == Use::member &&
                              target.kind() == K::table && refs.plain(ref)};
            auto const encoded{use == Use::encoded};
            if (group.value && !rep.type.value && !encoded && !relation && !nested) {
                return diagnostics.add<DiagnosticKind::missing_cpp_owner>(
                    {}, text(graph.name(target)), label);
            }

            auto const forward{forward_kind(target.kind())};
            auto const eligible{
                rep.module.value && forward != K::none && use != Use::complete &&
                ((signature && use == Use::declaration) || refs.form[ref] != K::value)};
            auto const cross{eligible && signature && use == Use::declaration};
            if (group.value && eligible && (group == rep.module || cross)) {
                forwards.at(group).emplace(target, forward);
            }

            if (target != owner && (owner.kind() != K::table || !function)) {
                edges.emplace_back(row, target);
            }
            if (group.value && rep.module.value && !eligible && !relation &&
                ((signature && target != owner) || owner.kind() == K::enum_array ||
                 (owner.kind() == K::record && !signature && !encoded) ||
                 (owner.kind() == K::table && use == Use::member))) {
                complete.emplace_back(row, target);
            }

            if (!rep.type.value) {
                return {};
            }

            auto type{types.reference(rep.type)};
            std::string suffix{refs.is_const[ref] ? " const" : ""};
            switch (refs.form[ref]) {
                case K::pointer:
                    suffix += "*";
                    break;
                case K::reference:
                    suffix += "&";
                    break;
                case K::rvalue_reference:
                    suffix += "&&";
                    break;
                default:
                    break;
            }
            if (!suffix.empty()) {
                type = types.decorate(type, "", suffix);
            }
            if (group.value && rep.module.value && group != rep.module && !cross && !relation &&
                !nested) {
                auto const dependency{
                    types.dependency(text(rep.spelling), text(headers.at(rep.module)))};
                type = types.with_dependencies(type, std::span{&dependency, 1});
            }
            uses[ref] = type;
            return {};
        };

        auto check = [&](std::span<TypeId const> ids) -> DiagnosticId {
            for (auto id : ids) {
                if (!graph.mappings.contains(id) || !graph.mappings.at(id).header.value) {
                    return diagnostics.add<DiagnosticKind::has_unknown_dependency>(
                        {}, text(graph.name(owner)), text(graph.name(id)));
                }
            }
            return {};
        };
        auto relation = [&](std::optional<SemanticRelationId> id) -> DiagnosticId {
            return id ? bind(graph.semantic_relations.target[*id], {}, Use::relation)
                      : DiagnosticId{};
        };
        auto const& functions{graph.functions};
        auto methods = [&](std::span<FunctionSchemaId const> ids,
                           std::string_view label) -> DiagnosticId {
            std::size_t index{};
            for (auto id : ids) {
                auto where{std::format("{} {}", label, text(functions.name[id]))};
                if (label != "const view function") {
                    where += std::format(" [{}]", index);
                }
                ++index;
                auto const declaration{
                    functions.definition_in_source[id] ||
                    (functions.body_lines[id].empty() && !functions.append_columns[id])};
                auto const use{owner.kind() == K::facade ? Use::ordinary
                               : declaration             ? Use::declaration
                                                         : Use::definition};
                RETURN_IF_ERROR(bind(functions.return_type[id], where + " return", use));
                for (auto parameter : functions.parameters[id]) {
                    auto const needs_complete{use != Use::ordinary &&
                                              graph.parameters.default_value[parameter]};
                    RETURN_IF_ERROR(
                        bind(graph.parameters.type[parameter],
                             where + " parameter " + text(graph.parameters.name[parameter]),
                             needs_complete ? Use::complete : use));
                }
                if (auto trailing{functions.trailing_return_type[id]}) {
                    RETURN_IF_ERROR(bind(*trailing, where + " trailing return", use));
                }
                RETURN_IF_ERROR(check(functions.dependencies[id]));
            }
            return {};
        };

        auto const& children{graph.children};
        switch (owner.kind()) {
            case K::enum_array:
                RETURN_IF_ERROR(bind(graph.enum_arrays.index_type[owner], "index"));
                RETURN_IF_ERROR(bind(graph.enum_arrays.value_type[owner], "value"));
                break;
            case K::integer_scalar:
                RETURN_IF_ERROR(relation(graph.integer_scalars.relationship[owner]));
                break;
            case K::facade:
                RETURN_IF_ERROR(bind(graph.facades.target_type[owner], "target"));
                RETURN_IF_ERROR(methods(graph.facades.methods[owner], "method"));
                RETURN_IF_ERROR(check(graph.facades.validation_dependencies[owner]));
                break;
            case K::record:
                for (auto child : graph.records.members[owner]) {
                    auto const label{"member " + text(children.name[child])};
                    RETURN_IF_ERROR(bind(children.type[child],
                                         label,
                                         graph.records.packed[owner] ? Use::encoded : Use::member));
                    if (auto const key{children.enum_accessor[child]}; is_valid(key)) {
                        RETURN_IF_ERROR(bind(key, label + " enum accessor"));
                    }
                    RETURN_IF_ERROR(relation(children.relationship[child]));
                }
                RETURN_IF_ERROR(methods(graph.records.functions[owner], "function"));
                break;
            case K::table: {
                auto const& columns{graph.soa_columns};
                for (auto column : graph.soas.members[owner]) {
                    RETURN_IF_ERROR(bind(
                        columns.type[column], "member " + text(columns.name[column]), Use::member));
                    RETURN_IF_ERROR(relation(columns.relationship[column]));
                }
                RETURN_IF_ERROR(methods(graph.soas.functions[owner], "function"));
                if (auto ref{graph.soas.equivalent_type[owner]}) {
                    RETURN_IF_ERROR(bind(*ref, "equivalent type"));
                }
                RETURN_IF_ERROR(
                    methods(graph.soas.const_view_functions[owner], "const view function"));
                RETURN_IF_ERROR(methods(graph.soas.mutable_view_functions[owner], "view function"));
                break;
            }
            case K::tagged_union:
                RETURN_IF_ERROR(
                    bind(children.type[graph.tagged_unions.tag[owner]], {}, Use::encoded));
                for (auto child : graph.tagged_unions.cases[owner]) {
                    if (auto ref{children.type[child]}; is_valid(ref)) {
                        RETURN_IF_ERROR(bind(ref, {}, Use::encoded));
                    }
                }
                break;
            default:
                break;
        }

        if (packed.contains(owner)) {
            for (auto const& p : graph.bit_layout(owner).placements) {
                if (module(p.type).value &&
                    (p.type.kind() == K::enum_ || boundary(p) ||
                     (p.type.kind() == K::record && packed.contains(p.type)))) {
                    complete.emplace_back(row, p.type);
                }
            }
        }
    }

    auto const dependencies{
        lispb::detail::dependency_ranges(graph.slot_count(), std::move(edges), true)};
    auto const required{
        lispb::detail::dependency_ranges(graph.slot_count(), std::move(complete), false)};
    RETURN_IF_ERROR(check_complete(diagnostics, graph, *this, required));
    auto const& projections{graph.records.s7_projection};
    for (auto root : graph.types()) {
        auto const record{root};
        if (record.kind() != LanguageKeyword::record || !projections[record]) {
            continue;
        }

        auto& includes{reader_includes[root]};
        auto const owner{module(root)};
        std::vector<TypeId> pending{root};

        for (std::size_t i{}; i < pending.size(); ++i) {
            auto const type{pending[i]};
            auto const provider{module(type)};
            if (provider != owner && reader_modules.contains(provider)) {
                includes.push_back({headers.at(provider), ReaderInclude::Kind::generated});
                continue;
            }

            auto const& projection{*projections[type]};

            for (auto header : projection.reader_includes) {
                includes.push_back({header, ReaderInclude::Kind::custom});
            }

            for (auto dependency : dependencies.of(graph.index(type))) {
                auto const target{dependency};
                if (target.kind() == LanguageKeyword::record && module(dependency) != owner &&
                    projections[target] && !std::ranges::contains(pending, dependency)) {
                    pending.push_back(dependency);
                }
            }
        }
    }
    for (auto group : graph.modules) {
        if (group.kind() != K::export_cpp) {
            continue;
        }
        auto& ordered{order[group]};
        std::set<TypeId> seen;
        auto visit = [&](auto&& self, TypeId declaration) -> void {
            if (!seen.insert(declaration).second) {
                return;
            }

            TypeId const type{declaration};

            for (auto targets :
                 {dependencies.of(graph.index(type)), required.of(graph.index(type))}) {
                for (auto node : targets) {
                    if (module(node) == group) {
                        self(self, node);
                    }
                }
            }

            ordered.push_back(declaration);
        };

        for (auto declaration : graph.output_groups.declarations[group]) {
            visit(visit, declaration);
        }
    }

    return {};
}
}
