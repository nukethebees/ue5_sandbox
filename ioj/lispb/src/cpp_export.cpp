#include "cpp_export.h"

#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace lispb::cpp {
auto module_include_path(std::string_view const header) -> std::string {
    std::filesystem::path const file{header};
    auto const path{file.generic_string()};
    constexpr std::string_view prefix{"include/"};

    if (path.starts_with(prefix)) {
        return path.substr(prefix.size());
    }

    if (auto const root{path.rfind("/include/")}; root != std::string::npos) {
        return path.substr(root + 1 + prefix.size());
    }

    return file.filename().generic_string();
}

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
                    CppTypes const& types,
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
            auto name = [&](TypeId id) {
                return types.spelling(output.representations.at(id).type);
            };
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

auto function_use(lispb::Functions const& functions, TypeId owner, lispb::FunctionId function)
    -> Use {
    if (owner.kind() == K::facade) {
        return Use::ordinary;
    }
    auto const declaration{owner.kind() == K::record && (functions.definition_in_source[function] ||
                                                         (functions.body_lines[function].empty() &&
                                                          !functions.append_columns[function]))};
    return declaration ? Use::declaration : Use::definition;
}

auto parameter_use(Use function, bool has_default) -> Use {
    return function != Use::ordinary && has_default ? Use::complete : function;
}

auto
    CppExport::lower_type(CppTypes& types, TypeExpression expression, HeaderId group, Use use) const
    -> CppTypeId {
    auto const rep{representation(expression.type)};
    if (!rep.type.value) {
        return {};
    }

    auto type{types.reference(rep.type)};
    std::string suffix{expression.is_const ? " const" : ""};
    switch (expression.form) {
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
    if (group.value && rep.header.value && group != rep.header &&
        !(use == Use::declaration && headers[group].forwards.contains(expression.type))) {
        auto const dependency{types.dependency(
            types.spelling(rep.type), types.strings().view(headers[rep.header].include_path))};
        type = types.with_dependencies(type, std::span{&dependency, 1});
    }

    return type;
}

auto CppExport::resolve(Diagnostics& diagnostics,
                        TypeGraph const& graph,
                        SemanticModel const& semantics,
                        Requests requests,
                        CppTypes& types) -> DiagnosticId {
    using Result = DiagnosticId;
    auto& strings{types.strings()};
    auto text = [&](StringId name) { return std::string{strings.view(name)}; };

    settings = std::move(requests.settings);
    representations[TypeId::boolean()] = {types.std.bool_, {}};

    for (auto const& [id, mapping] : requests.mappings) {
        auto const name{text(mapping.spelling)};
        std::vector<TypeDependencyId> includes;
        if (mapping.header.value) {
            includes.push_back(types.dependency(name, text(mapping.header)));
        }

        if (auto integer{fixed_width_integer(name)}; integer && id.kind() == K::integer_scalar) {
            if (graph.integer_scalars.bit_width[id].get() > bit_count(integer->type.width()) ||
                integer->type.is_signed() != (graph.integer_scalars.signedness[id] != 0)) {
                return diagnostics
                    .add<DiagnosticKind::conflicting_scalar_descriptions_for_cpp_type>(mapping.span,
                                                                                       name);
            }
        }

        representations[id] = {types.intern(name, includes), {}};
    }

    std::set<HeaderId> reader_modules;
    headers.reserve(requests.headers.size());
    for (auto& request : requests.headers) {
        auto& header{headers.emplace_back()};
        HeaderId const group{static_cast<std::uint32_t>(headers.size())};
        header.file = std::move(request.file);
        header.include_path = strings.intern(module_include_path(text(header.file.header)));
        auto const scope{header.file.namespace_name};
        for (auto id : request.declarations) {
            auto name{graph.name(id)};
            if (scope.value) {
                name = strings.intern(std::format("{}::{}", text(scope), text(name)));
            }
            representations[id] = {types.intern(text(name)), group};
            if (id.kind() == K::tagged_union || id.kind() == K::integer_scalar ||
                (id.kind() == K::record && graph.records.packed[id])) {
                packed.try_emplace(id);
            }
            if (id.kind() == K::record && graph.records.readers[id].needs_reader()) {
                reader_modules.insert(group);
            }
        }
    }

    std::vector<lispb::detail::TypeDependencyEdge> edges;
    std::vector<lispb::detail::TypeDependencyEdge> complete;
    for (auto owner : graph.types()) {
        if (owner == TypeId::boolean() || owner.kind() == K::external_type ||
            owner.kind() == K::floating_point) {
            continue;
        }

        auto const group{this->owner(owner)};
        auto const row{graph.index(owner)};
        auto bind = [&](TypeExpression ref,
                        std::string_view label,
                        Use use = Use::ordinary) -> DiagnosticId {
            auto const target{ref.type};
            auto const rep{representation(target)};
            auto const function{use == Use::declaration || use == Use::definition ||
                                use == Use::complete};
            auto const signature{owner.kind() == K::record && function};
            auto const nested{owner.kind() == K::table && use == Use::member &&
                              target.kind() == K::table && ref.plain()};
            auto const encoded{use == Use::encoded};
            if (group.value && !rep.type.value && !encoded && !nested) {
                return diagnostics.add<DiagnosticKind::missing_cpp_owner>(
                    {}, text(graph.name(target)), label);
            }

            auto const forward{forward_kind(target.kind())};
            auto const eligible{rep.header.value && forward != K::none && use != Use::complete &&
                                ((signature && use == Use::declaration) || !ref.by_value())};
            auto const cross{eligible && signature && use == Use::declaration};
            if (group.value && eligible && (group == rep.header || cross)) {
                headers[group].forwards.emplace(target, forward);
            }

            if (target != owner && (owner.kind() != K::table || !function)) {
                edges.emplace_back(row, target);
            }
            if (group.value && rep.header.value && !eligible &&
                ((signature && target != owner) || owner.kind() == K::enum_array ||
                 (owner.kind() == K::record && !signature && !encoded) ||
                 (owner.kind() == K::table && use == Use::member))) {
                complete.emplace_back(row, target);
            }

            return {};
        };

        auto check = [&](std::span<TypeId const> ids) -> DiagnosticId {
            for (auto id : ids) {
                if (!requests.mappings.contains(id) || !requests.mappings.at(id).header.value) {
                    return diagnostics.add<DiagnosticKind::has_unknown_dependency>(
                        {}, text(graph.name(owner)), text(graph.name(id)));
                }
            }
            return {};
        };
        auto relation = [&](std::optional<SemanticRelationId> id) {
            if (id) {
                auto const target{graph.semantic_relations.target[*id]};
                if (target != owner) {
                    edges.emplace_back(row, target);
                }
            }
        };
        auto const& functions{semantics.functions};
        auto methods = [&](std::span<lispb::FunctionId const> ids,
                           std::string_view label) -> DiagnosticId {
            std::size_t index{};
            for (auto id : ids) {
                auto where{std::format("{} {}", label, text(functions.name[id]))};
                if (label != "const view function") {
                    where += std::format(" [{}]", index);
                }
                ++index;
                auto const use{function_use(functions, owner, id)};
                RETURN_IF_ERROR(bind(functions.return_type[id], where + " return", use));
                for (auto parameter : functions.parameters[id]) {
                    RETURN_IF_ERROR(
                        bind(semantics.parameters.type[parameter],
                             where + " parameter " + text(semantics.parameters.name[parameter]),
                             parameter_use(
                                 use, semantics.parameters.default_value[parameter].has_value())));
                }
                if (auto trailing{functions.trailing_return_type[id]}; is_valid(trailing.type)) {
                    RETURN_IF_ERROR(bind(trailing, where + " trailing return", use));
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
                relation(graph.integer_scalars.relationship[owner]);
                break;
            case K::facade:
                RETURN_IF_ERROR(bind(semantics.facades.target_type[owner], "target"));
                RETURN_IF_ERROR(methods(semantics.facades.methods[owner], "method"));
                RETURN_IF_ERROR(check(semantics.facades.validation_dependencies[owner]));
                break;
            case K::record:
                for (auto child : graph.records.members[owner]) {
                    auto const label{"member " + text(children.name[child])};
                    RETURN_IF_ERROR(bind(children.type[child],
                                         label,
                                         graph.records.packed[owner] ? Use::encoded : Use::member));
                    if (auto const key{children.enum_accessor[child]}; is_valid(key.type)) {
                        RETURN_IF_ERROR(bind(key, label + " enum accessor"));
                    }
                    relation(children.relationship[child]);
                }
                RETURN_IF_ERROR(methods(semantics.records.functions[owner], "function"));
                break;
            case K::table: {
                auto const& columns{graph.soa_columns};
                for (auto column : graph.soas.members[owner]) {
                    RETURN_IF_ERROR(bind(
                        columns.type[column], "member " + text(columns.name[column]), Use::member));
                    relation(columns.relationship[column]);
                }
                RETURN_IF_ERROR(methods(semantics.soas.functions[owner], "function"));
                if (auto ref{graph.soas.equivalent_type[owner]}; is_valid(ref.type)) {
                    RETURN_IF_ERROR(bind(ref, "equivalent type"));
                }
                RETURN_IF_ERROR(
                    methods(semantics.soas.const_view_functions[owner], "const view function"));
                RETURN_IF_ERROR(
                    methods(semantics.soas.mutable_view_functions[owner], "view function"));
                break;
            }
            case K::tagged_union:
                RETURN_IF_ERROR(
                    bind(children.type[graph.tagged_unions.tag[owner]], {}, Use::encoded));
                for (auto child : graph.tagged_unions.cases[owner]) {
                    if (auto ref{children.type[child]}; is_valid(ref.type)) {
                        RETURN_IF_ERROR(bind(ref, {}, Use::encoded));
                    }
                }
                break;
            default:
                break;
        }

        if (packed.contains(owner)) {
            for (auto const& p : graph.bit_layout(owner).placements) {
                if (this->owner(p.type).value &&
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
    RETURN_IF_ERROR(check_complete(diagnostics, graph, *this, types, required));
    auto const& projections{graph.records.s7_projection};
    for (auto root : graph.types()) {
        if (root.kind() != LanguageKeyword::record || !projections[root]) {
            continue;
        }

        auto& includes{reader_includes[root]};
        auto const owner{this->owner(root)};
        std::vector<TypeId> pending{root};

        for (std::size_t i{}; i < pending.size(); ++i) {
            auto const type{pending[i]};
            auto const provider{this->owner(type)};
            if (provider != owner && reader_modules.contains(provider)) {
                includes.push_back(
                    {headers[provider].include_path, ReaderInclude::Kind::generated});
                continue;
            }

            auto const& projection{*projections[type]};

            for (auto header : projection.reader_includes) {
                includes.push_back({header, ReaderInclude::Kind::custom});
            }

            for (auto dependency : dependencies.of(graph.index(type))) {
                auto const target{dependency};
                if (target.kind() == LanguageKeyword::record && this->owner(dependency) != owner &&
                    projections[target] && !std::ranges::contains(pending, dependency)) {
                    pending.push_back(dependency);
                }
            }
        }
    }
    HeaderId group;
    for (auto const& request : requests.headers) {
        ++group.value;
        auto& ordered{headers[group].order};
        std::set<TypeId> seen;
        auto visit = [&](auto&& self, TypeId declaration) -> void {
            if (!seen.insert(declaration).second) {
                return;
            }

            for (auto targets : {dependencies.of(graph.index(declaration)),
                                 required.of(graph.index(declaration))}) {
                for (auto node : targets) {
                    if (this->owner(node) == group) {
                        self(self, node);
                    }
                }
            }

            ordered.push_back(declaration);
        };

        for (auto declaration : request.declarations) {
            visit(visit, declaration);
        }
    }

    return {};
}
}
