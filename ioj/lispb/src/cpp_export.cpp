#include "cpp_export.h"

#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/type_reference_traversal.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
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

auto CppExport::resolve(Diagnostics& diagnostics,
                        Manifest const& manifest,
                        TypeGraph const& graph,
                        CppTypes& types) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const& store{manifest.declarations};
    auto const& refs{store.type_refs};
    auto& strings{types.strings()};
    auto text = [&](StringId name) { return std::string{strings.view(name)}; };

    for (auto id : graph.types()) {
        representations.try_emplace(id);
    }
    representations.at(TypeId::boolean()) = {
        types.spelling_id(types.std.bool_), {}, {}, types.std.bool_};

    for (auto const& [binding, mapping] : store.mappings) {
        auto const id{TypeId{store.bindings.at(binding).declaration}};
        auto const name{text(mapping.spelling)};
        std::vector<TypeDependencyId> includes;
        if (mapping.header.value) {
            includes.push_back(types.dependency(name, text(mapping.header)));
        }

        if (auto integer{fixed_width_integer(name)}; integer && id.kind() == K::integer_scalar) {
            auto const domain{store.integer_scalars.domain[id.declaration()]};
            if (store.integer_domains.bit_width[domain].get() > bit_count(integer->type.width()) ||
                integer->type.is_signed() != (store.integer_domains.signedness[domain] != 0)) {
                return diagnostics
                    .add<DiagnosticKind::conflicting_scalar_descriptions_for_cpp_type>(mapping.span,
                                                                                       name);
            }
        }

        representations.at(id) = {mapping.spelling, {}, {}, types.intern(name, includes)};
    }

    std::map<ModuleHandle, std::vector<DeclarationHandle>> expanded;
    std::map<ModuleHandle, StringId> headers;
    std::set<ModuleHandle> reader_modules;
    for (auto group : manifest.modules) {
        if (group.kind() != K::export_cpp) {
            continue;
        }

        auto const settings{store.module_settings(group)};
        auto const& modules{store.module_settings_store};
        auto const scope{modules.namespace_name[settings].value_or(StringId{})};
        headers[group] = strings.intern(module_include_path(text(modules.header[settings])));
        auto& members{expanded[group]};
        members = store.expanded_declarations(group);
        forwards.try_emplace(group);

        for (auto source : members) {
            TypeId const id{source};
            auto name{graph.name(id)};
            if (scope.value) {
                name = strings.intern(std::format("{}::{}", text(scope), text(name)));
            }
            representations.at(id) = {name, scope, group, types.intern(text(name))};
            if (id.kind() == K::tagged_union || id.kind() == K::integer_scalar ||
                (id.kind() == K::record && store.records.packed[source])) {
                packed.try_emplace(id);
            }
            if (id.kind() == K::record && graph.definitions().records.readers[id].needs_reader()) {
                reader_modules.insert(group);
            }
        }
    }

    uses.resize(refs.name.size());
    std::vector<lispb::detail::TypeDependencyEdge> edges;
    std::vector<lispb::detail::TypeDependencyEdge> complete;
    for (auto owner : graph.types()) {
        auto const source{owner.declaration()};
        if (!source.value || owner.kind() == K::external_type ||
            owner.kind() == K::floating_point) {
            continue;
        }

        auto const group{module(owner)};
        auto const row{graph.index(owner)};
        auto bind = [&](TypeReferenceRole const& role,
                        TypeRefId ref,
                        TypeReferenceKind kind) -> DiagnosticId {
            using Category = TypeReferenceCategory;
            using Part = TypeReferencePart;
            using Kind = TypeReferenceKind;
            auto const target{graph.type(ref)};
            auto const& rep{representations.at(target)};
            auto const signature{owner.kind() == K::record && kind != Kind::ordinary};
            auto const relation{role.part == Part::relationship};
            auto const nested{owner.kind() == K::table && role.category == Category::member &&
                              role.part == Part::direct && target.kind() == K::table &&
                              refs.plain(ref)};
            auto const encoded{owner.kind() == K::tagged_union ||
                               (owner.kind() == K::record && store.records.packed[source] &&
                                role.part != Part::enum_accessor &&
                                role.category != Category::function)};
            if (group.value && !rep.type.value && !encoded && !relation && !nested) {
                return diagnostics.add<DiagnosticKind::missing_cpp_owner>(
                    {}, text(graph.name(target)), type_reference_role_text(strings, role));
            }

            auto const forward{forward_kind(target.kind())};
            auto const eligible{
                rep.module.value && forward != K::none && kind != Kind::complete_definition &&
                ((signature && kind == Kind::function_declaration) || refs.form[ref] != K::value)};
            auto const cross{eligible && signature && kind == Kind::function_declaration};
            if (group.value && eligible && (group == rep.module || cross)) {
                forwards.at(group).emplace(target, forward);
            }

            if (target != owner && (owner.kind() != K::table || kind == Kind::ordinary)) {
                edges.emplace_back(row, target);
            }
            if (group.value && rep.module.value && !eligible && !relation &&
                ((signature && target != owner) || owner.kind() == K::enum_array ||
                 (owner.kind() == K::record && !signature &&
                  (!encoded || role.part == Part::enum_accessor)) ||
                 (owner.kind() == K::table && role.category == Category::member))) {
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

        RETURN_IF_ERROR(visit_type_references(store, source, bind));

        if (packed.contains(owner)) {
            for (auto const& p : graph.bit_layout(owner).placements) {
                if (module(p.type).value &&
                    (p.type.kind() == K::enum_ || boundary(p) ||
                     (p.type.kind() == K::record && packed.contains(p.type)))) {
                    complete.emplace_back(row, p.type);
                }
            }
        }

        auto check = [&](SchemaRange<BindingId> ids) -> DiagnosticId {
            for (auto id : store.items(ids)) {
                if (!store.mappings.contains(id) || !store.mappings.at(id).header.value) {
                    return diagnostics.add<DiagnosticKind::has_unknown_dependency>(
                        {}, text(graph.name(owner)), text(store.bindings.at(id).name));
                }
            }
            return {};
        };
        auto functions = [&](SchemaRange<FunctionSchemaId> methods) -> DiagnosticId {
            for (auto method : store.items(methods)) {
                RETURN_IF_ERROR(check(store.functions.dependencies[method]));
            }
            return {};
        };

        switch (owner.kind()) {
            case K::facade:
                RETURN_IF_ERROR(check(store.facades.validation_dependencies[source]));
                break;
            case K::record:
                RETURN_IF_ERROR(functions(store.records.functions[source]));
                break;
            case K::table:
                RETURN_IF_ERROR(functions(store.soas.functions[source]));
                RETURN_IF_ERROR(functions(store.soas.const_view_functions[source]));
                RETURN_IF_ERROR(functions(store.soas.mutable_view_functions[source]));
                break;
            default:
                break;
        }
    }

    auto const dependencies{
        lispb::detail::dependency_ranges(graph.slot_count(), std::move(edges), true)};
    auto const required{
        lispb::detail::dependency_ranges(graph.slot_count(), std::move(complete), false)};
    RETURN_IF_ERROR(check_complete(diagnostics, graph, *this, required));
    auto const& projections{store.records.s7_projection};
    for (auto root : graph.types()) {
        auto const record{root.declaration()};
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

            auto const& projection{*projections[type.declaration()]};

            for (auto header : store.items(projection.reader_includes)) {
                includes.push_back({header, ReaderInclude::Kind::custom});
            }

            for (auto dependency : dependencies.of(graph.index(type))) {
                auto const target{dependency.declaration()};
                if (target.value && target.kind() == LanguageKeyword::record &&
                    module(dependency) != owner && projections[target] &&
                    !std::ranges::contains(pending, dependency)) {
                    pending.push_back(dependency);
                }
            }
        }
    }
    for (auto const& [group, decls] : expanded) {
        auto& ordered{order[group]};
        std::set<DeclarationHandle> seen;
        auto visit = [&](auto&& self, DeclarationHandle declaration) -> void {
            if (!seen.insert(declaration).second) {
                return;
            }

            TypeId const type{declaration};

            for (auto targets :
                 {dependencies.of(graph.index(type)), required.of(graph.index(type))}) {
                for (auto node : targets) {
                    if (module(node) == group) {
                        self(self, node.declaration());
                    }
                }
            }

            ordered.push_back(declaration);
        };

        for (auto declaration : decls) {
            visit(visit, declaration);
        }
    }

    return {};
}
}
