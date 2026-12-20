#include "cpp_export.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
    auto const name{types.spelling(type)};
    auto const fixed{fixed_width_integer(name)};
    auto const integer{fixed ? fixed->type : types.integer_type(type)};
    if (integer.is_valid()) {
        return id.kind() == TypeKind::IntegerScalar &&
               graph.bit_width(id) <= bit_count(integer.width()) &&
               integer.is_signed() == (graph.integer_scalars.signedness[id.index()] != 0);
    }

    if (name == "float" || name == "double") {
        auto const format{name == "float" ? K::Ieee754Binary32 : K::Ieee754Binary64};
        return id.kind() == TypeKind::FloatingPoint && graph.float_formats[id.index()] == format;
    }

    return name != "bool" && name != "char" && name != "void";
}
}

auto storage_bits(std::uint32_t bits) -> std::uint32_t {
    return bits <= 8 ? 8 : bits <= 16 ? 16 : bits <= 32 ? 32 : 64;
}

auto CppExport::representation(TypeId id) const -> Representation {
    if (!id.is_valid()) {
        return {};
    }

    auto const& rows{representations[id.kind()]};
    assert(id.index() < rows.size());
    return rows[id.index()];
}

auto CppExport::packed_owner(TypeGraph const& graph, TypeId type) const -> bool {
    return owner(type) != HeaderId{} &&
           (type.kind() == TypeKind::TaggedUnion || type.kind() == TypeKind::IntegerScalar ||
            (type.kind() == TypeKind::Record && graph.records.packed[type.index()]));
}

auto CppExport::lower_type(CppTypes& types, TypeExpression expression, HeaderId group) const
    -> CppTypeId {
    auto const rep{representation(expression.type)};
    if (rep.type == CppTypeId{}) {
        return {};
    }

    auto type{types.reference(rep.type)};
    std::string suffix{expression.is_const ? " const" : ""};
    switch (expression.form) {
        case K::Pointer:
            suffix += "*";
            break;
        case K::Reference:
            suffix += "&";
            break;
        case K::RvalueReference:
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
    auto& strings{types.strings()};
    auto text = [&](StringId name) { return std::string{strings.view(name)}; };

    post_targets = std::move(requests.post_targets);
    post_fragments = std::move(requests.post_fragments);

    auto const kind_count{representations.size()};
    for (std::size_t i{}; i < kind_count; ++i) {
        auto const kind{static_cast<TypeKind>(i)};
        representations[kind].resize(graph.count(kind));
    }

    assert(!representations[TypeKind::Boolean].empty());
    representations[TypeKind::Boolean][0] = {types.std.bool_, {}};

    for (auto const& [id, mapping] : requests.mappings) {
        auto const name{text(mapping.spelling)};
        std::vector<StringId> includes;
        if (mapping.header.value) {
            includes.push_back(mapping.header);
        }

        auto const type{types.intern(name, includes)};
        if (!compatible_scalar(graph, id, types, type)) {
            return diagnostics.add<DiagnosticKind::ConflictingScalarDescriptionsForCppType>(
                mapping.span, name);
        }

        assert(id.is_valid());
        assert(id.index() < representations[id.kind()].size());
        representations[id.kind()][id.index()] = {type, {}};
    }

    auto const header_count{requests.headers.size()};
    assert(header_count <= std::numeric_limits<std::uint32_t>::max());
    headers.reserve(header_count);
    for (auto& request : requests.headers) {
        HeaderId const group{static_cast<std::uint32_t>(headers.size())};
        auto& header{headers.emplace_back()};
        header.file = std::move(request.file);
        header.declarations = std::move(request.declarations);
        header.include_path = strings.intern(module_include_path(text(header.file.header)));
        auto const scope{header.file.namespace_name};
        for (auto id : header.declarations) {
            auto name{pascal_case(text(graph.name(id)))};
            if (scope.value) {
                name = std::format("{}::{}", text(scope), name);
            }

            assert(id.is_valid());
            assert(id.index() < representations[id.kind()].size());
            representations[id.kind()][id.index()] = {types.intern(name), group};
        }
    }

    for (auto target : post_targets) {
        if (owner(target) == HeaderId{}) {
            return diagnostics.add<DiagnosticKind::MissingCppOwner>(
                {}, text(graph.name(target)), "post");
        }
    }

    return {};
}
}
