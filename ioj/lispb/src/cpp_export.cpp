#include "cpp_export.h"

#include "type_layouts.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/integer_type.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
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
auto native_integer(CppTypes const& types, CppTypeId type) -> IntegerType {
    auto const fixed{fixed_width_integer(types.spelling(type))};
    return fixed ? fixed->type : types.integer_type(type);
}

auto
    compatible_scalar(TypeGraph const& graph, TypeId id, std::string_view name, IntegerType integer)
        -> bool {
    if (integer.is_valid()) {
        return id.kind() == TypeKind::IntegerScalar &&
               graph.bit_width(id) <= bit_count(integer.width()) &&
               integer.is_signed() == graph.is_signed_integer(id);
    }

    if (name == "float" || name == "double") {
        auto const format{name == "float" ? FloatingPointFormat::Ieee754Binary32
                                          : FloatingPointFormat::Ieee754Binary64};
        return id.kind() == TypeKind::FloatingPointScalar &&
               graph.floating_point_format(id) == format;
    }

    return name != "bool" && name != "char" && name != "void";
}
}

auto CppExport::representation(TypeId id) const -> Representation {
    auto const& rows{representations[id.kind()]};
    auto const row{id.metadata_row()};
    assert(row < rows.size());
    return rows[row];
}

auto CppExport::packed_owner(TypeGraph const& graph, TypeId type) const -> bool {
    return owner(type) != HeaderId{} &&
           (type.kind() == TypeKind::TaggedUnion || type.kind() == TypeKind::IntegerScalar ||
            (type.kind() == TypeKind::Record && graph.records().packed[type.record().value()]));
}

auto CppExport::lower_type(CppTypes& types, TypeId id, HeaderId owner) const -> CppTypeId {
    auto const rep{representation(id)};
    if (rep.type == CppTypeId{}) {
        return {};
    }

    auto type{types.reference(rep.type)};
    if (rep.header != HeaderId{} && owner != rep.header) {
        auto const dependency{headers[rep.header.value].include_path};
        type = types.with_dependencies(type, std::span{&dependency, 1});
    }

    return type;
}

auto CppExport::resolve(Diagnostics& diagnostics,
                        Strings& strings,
                        TypeGraph const& graph,
                        Requests requests,
                        CppTypes& types,
                        TypeLayouts& layouts) -> DiagnosticId {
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
        if (mapping.alignment &&
            (id.kind() != TypeKind::Record || graph.records().packed[id.record().value()])) {
            return diagnostics.add<DiagnosticKind::InvalidMappedAlignment>(
                mapping.span, graph.name(id), "only ordinary records support alignment");
        }

        auto const name{text(mapping.spelling)};
        std::vector<StringId> includes;
        if (mapping.header.value) {
            includes.push_back(mapping.header);
        }

        auto const type{types.intern(name, includes)};
        auto const integer{native_integer(types, type)};
        if (!compatible_scalar(graph, id, name, integer)) {
            return diagnostics.add<DiagnosticKind::ConflictingScalarDescriptionsForCppType>(
                mapping.span, name);
        }

        if (integer.is_valid()) {
            layouts.set_integer_storage(id,
                                        static_cast<std::size_t>(bit_count(integer.width())) / 8);
        }

        if (mapping.alignment) {
            layouts.set_record_alignment(id, mapping.alignment);
        }

        auto const row{id.metadata_row()};
        assert(row < representations[id.kind()].size());
        representations[id.kind()][row] = {type, {}};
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

            auto const row{id.metadata_row()};
            assert(row < representations[id.kind()].size());
            representations[id.kind()][row] = {types.intern(name), group};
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
