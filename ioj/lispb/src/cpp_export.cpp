#include "cpp_export.h"

#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/packed_integer_value.h>
#include <lispb/records.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <set>
#include <span>
#include <string>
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

auto compatible_scalar(TypeGraph const& graph, TypeId id, CppTypes const& types, CppTypeId type)
    -> bool {
    if (id.kind() == K::external_type) {
        return true;
    }

    auto const name{types.spelling(type)};
    auto const fixed{fixed_width_integer(name)};
    auto const integer{fixed ? fixed->type : types.integer_type(type)};
    if (integer.is_valid()) {
        return id.kind() == K::integer_scalar &&
               graph.bit_width(id) <= bit_count(integer.width()) &&
               integer.is_signed() == (graph.integer_scalars.signedness[id.index()] != 0);
    }

    if (name == "float" || name == "double") {
        auto const format{name == "float" ? K::ieee754_binary32 : K::ieee754_binary64};
        return id.kind() == K::floating_point && graph.float_formats[id.index()] == format;
    }

    return name != "bool" && name != "char" && name != "void";
}

auto can_forward_declare(TypeId type) -> bool {
    auto const kind{type.kind()};
    return kind == K::table || kind == K::tagged_union || kind == K::integer_scalar ||
           kind == K::record;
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
                return types.spelling(output.representation(graph, id).type);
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

auto storage_bits(std::uint32_t bits) -> std::uint32_t {
    return bits <= 8 ? 8 : bits <= 16 ? 16 : bits <= 32 ? 32 : 64;
}

auto CppExport::representation(TypeGraph const& graph, TypeId id) const -> Representation {
    if (!is_valid(id)) {
        return {};
    }

    return representations[graph.index(id)];
}

auto CppExport::packed_owner(TypeGraph const& graph, TypeId type) const -> bool {
    return owner(graph, type) != HeaderId{} &&
           (type.kind() == K::tagged_union || type.kind() == K::integer_scalar ||
            (type.kind() == K::record && graph.records.packed[type.index()]));
}

auto CppExport::lower_type(TypeGraph const& graph,
                           CppTypes& types,
                           TypeExpression expression,
                           HeaderId group) const -> CppTypeId {
    auto const rep{representation(graph, expression.type)};
    if (rep.type == CppTypeId{}) {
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
    if (group != HeaderId{} && rep.header != HeaderId{} && group != rep.header) {
        auto const dependency{headers[rep.header.value].include_path};
        type = types.with_dependencies(type, std::span{&dependency, 1});
    }

    return type;
}

auto CppExport::resolve(Diagnostics& diagnostics,
                        TypeGraph const& graph,
                        Requests requests,
                        CppTypes& types) -> DiagnosticId {
    using Result = DiagnosticId;
    auto& strings{types.strings()};
    auto text = [&](StringId name) { return std::string{strings.view(name)}; };

    post_targets = std::move(requests.post_targets);
    post_fragments = std::move(requests.post_fragments);

    representations.resize(graph.slot_count());
    representations[graph.index(TypeId::boolean())] = {types.std.bool_, {}};

    for (auto const& [id, mapping] : requests.mappings) {
        auto const name{text(mapping.spelling)};
        std::vector<StringId> includes;
        if (mapping.header.value) {
            includes.push_back(mapping.header);
        }

        auto const type{types.intern(name, includes)};
        if (!compatible_scalar(graph, id, types, type)) {
            return diagnostics.add<DiagnosticKind::conflicting_scalar_descriptions_for_cpp_type>(
                mapping.span, name);
        }

        representations[graph.index(id)] = {type, {}};
    }

    auto const header_count{requests.headers.size()};
    assert(header_count <= std::numeric_limits<std::uint32_t>::max());
    headers.reserve(header_count);
    for (auto& request : requests.headers) {
        HeaderId const group{static_cast<std::uint32_t>(headers.size())};
        auto& header{headers.emplace_back()};
        header.file = std::move(request.file);
        header.include_path = strings.intern(module_include_path(text(header.file.header)));
        auto const scope{header.file.namespace_name};
        for (auto id : request.declarations) {
            auto name{graph.name(id)};
            if (scope.value) {
                name = strings.intern(std::format("{}::{}", text(scope), text(name)));
            }
            representations[graph.index(id)] = {types.intern(text(name)), group};
        }
    }

    for (auto target : post_targets) {
        if (owner(graph, target) == HeaderId{}) {
            return diagnostics.add<DiagnosticKind::missing_cpp_owner>(
                {}, text(graph.name(target)), "post");
        }
    }

    enum class Use { ordinary, member, encoded };
    std::vector<lispb::detail::TypeDependencyEdge> edges;
    std::vector<lispb::detail::TypeDependencyEdge> complete;
    for (auto owner : graph.types()) {
        if (owner == TypeId::boolean() || owner.kind() == K::external_type ||
            owner.kind() == K::floating_point) {
            continue;
        }

        auto const slot{graph.index(owner)};
        auto const group{representations[slot].header};
        auto bind = [&](TypeExpression ref,
                        std::string_view label,
                        Use use = Use::ordinary) -> DiagnosticId {
            auto const target{ref.type};
            auto const rep{representation(graph, target)};
            auto const nested{owner.kind() == K::table && use == Use::member &&
                              target.kind() == K::table && ref.plain()};
            auto const encoded{use == Use::encoded};
            if (group != HeaderId{} && rep.type == CppTypeId{} && !encoded && !nested) {
                return diagnostics.add<DiagnosticKind::missing_cpp_owner>(
                    {}, text(graph.name(target)), label);
            }

            auto const eligible{rep.header != HeaderId{} && can_forward_declare(target) &&
                                !ref.by_value()};
            if (group != HeaderId{} && eligible && group == rep.header) {
                auto& forwards{headers[group.value].forwards};
                if (!std::ranges::contains(forwards, target)) {
                    forwards.push_back(target);
                }
            }

            if (target != owner) {
                edges.emplace_back(slot, target);
            }
            if (group != HeaderId{} && rep.header != HeaderId{} && !eligible &&
                (owner.kind() == K::enum_array || (owner.kind() == K::record && !encoded) ||
                 (owner.kind() == K::table && use == Use::member))) {
                complete.emplace_back(slot, target);
            }

            return {};
        };

        auto const row{owner.index()};
        switch (owner.kind()) {
            case K::enum_array:
                RETURN_IF_ERROR(bind(graph.enum_arrays.index_type[row], "index"));
                RETURN_IF_ERROR(bind(graph.enum_arrays.value_type[row], "value"));
                break;
            case K::record:
                for (auto child : graph.records.members(owner)) {
                    auto const label{"member " + text(graph.records.member_name[child])};
                    RETURN_IF_ERROR(bind(graph.records.member_type[child],
                                         label,
                                         graph.records.packed[row] ? Use::encoded : Use::member));
                }
                if (auto const key{graph.records.accessor_enum[row]}; is_valid(key)) {
                    RETURN_IF_ERROR(bind(TypeExpression{key}, "enum accessor"));
                }
                break;
            case K::table: {
                auto const& soas{graph.soas};
                for (auto column : soas.members(owner)) {
                    RETURN_IF_ERROR(bind(soas.column_type[column],
                                         "member " + text(soas.column_name[column]),
                                         Use::member));
                }
                if (auto ref{soas.equivalent_type[row]}; is_valid(ref.type)) {
                    RETURN_IF_ERROR(bind(ref, "equivalent type"));
                }
                break;
            }
            case K::tagged_union:
                RETURN_IF_ERROR(
                    bind(TypeExpression{graph.tagged_unions.tags[row]}, {}, Use::encoded));
                for (auto payload : graph.tagged_unions.cases(owner)) {
                    if (is_valid(payload)) {
                        RETURN_IF_ERROR(bind(TypeExpression{payload}, {}, Use::encoded));
                    }
                }
                break;
            default:
                break;
        }

        if (packed_owner(graph, owner)) {
            auto const bits{graph.bit_width(owner)};
            if (!bits || bits > 64) {
                return diagnostics
                    .add<DiagnosticKind::packed_cpp_owners_require_an_encoding_between_1_and_64>(
                        {}, text(graph.name(owner)));
            }

            if (owner.kind() == K::record) {
                auto const invalid{graph.records.invalid_value[row]};
                if (invalid && *invalid > integer_mask(storage_bits(bits))) {
                    return diagnostics
                        .add<DiagnosticKind::invalid_value_exceeds_the_owning_storage>(
                            {}, text(graph.name(owner)));
                }
            }

            auto visit = [&](auto&& self, TypeId type, bool payload) -> DiagnosticId {
                if (type.kind() == K::enum_ && graph.enums.signedness[type.index()]) {
                    return diagnostics
                        .add<DiagnosticKind::packed_enum_members_require_an_unsigned_encoding>(
                            {}, text(graph.name(type)));
                }

                auto const typed{packed_owner(graph, type)};
                if (type != owner && this->owner(graph, type) != HeaderId{} &&
                    (type.kind() == K::enum_ ||
                     (typed && (payload || type.kind() != K::integer_scalar)))) {
                    complete.emplace_back(slot, type);
                    if (typed && (payload || type.kind() == K::tagged_union)) {
                        return {};
                    }
                }

                if (type.kind() == K::record) {
                    for (auto member : graph.records.members(type)) {
                        RETURN_IF_ERROR(self(self, graph.records.member_type.type(member), false));
                    }
                } else if (type.kind() == K::tagged_union) {
                    RETURN_IF_ERROR(self(self, graph.tagged_unions.tags[type.index()], false));
                    for (auto target : graph.tagged_unions.cases(type)) {
                        if (is_valid(target)) {
                            RETURN_IF_ERROR(self(self, target, true));
                        }
                    }
                }

                return {};
            };
            RETURN_IF_ERROR(visit(visit, owner, false));
        }
    }

    auto const dependencies{
        lispb::detail::dependency_ranges(graph.slot_count(), std::move(edges), true)};
    auto const required{
        lispb::detail::dependency_ranges(graph.slot_count(), std::move(complete), false)};
    RETURN_IF_ERROR(check_complete(diagnostics, graph, *this, types, required));

    for (std::uint32_t row{}; row < header_count; ++row) {
        HeaderId const group{row};
        auto const& request{requests.headers[row]};
        auto& ordered{headers[row].order};
        std::set<TypeId> seen;
        auto visit = [&](auto&& self, TypeId declaration) -> void {
            if (!seen.insert(declaration).second) {
                return;
            }

            for (auto targets : {dependencies.of(graph.index(declaration)),
                                 required.of(graph.index(declaration))}) {
                for (auto node : targets) {
                    if (this->owner(graph, node) == group) {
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
