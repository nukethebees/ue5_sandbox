#include "cpp_export.h"

#include "type_layouts.h"
#include <ioj/paths.h>
#include <ioj/strings.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/integer_type.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/records.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp {
auto module_include_path(std::string_view const header) noexcept -> std::string {
    std::string path{header};
    std::ranges::replace(path, '\\', '/');
    constexpr std::string_view prefix{"include/"};

    if (path.starts_with(prefix)) {
        return path.substr(prefix.size());
    }

    if (auto const root{path.rfind("/include/")}; root != std::string::npos) {
        return path.substr(root + 1 + prefix.size());
    }

    return std::string{ioj::paths::filename(path)};
}

namespace {
auto native_integer(CppTypes const& types, CppTypeId type) -> IntegerType {
    auto const spelling{types.spelling(type)};
    auto const fixed{fixed_width_integer(spelling.as_view())};
    return fixed ? fixed->type : types.integer_type(type);
}

auto
    compatible_scalar(TypeGraph const& graph, TypeId id, std::string_view name, IntegerType integer)
        -> bool {
    if (integer.is_valid()) {
        return is_integer(id.kind()) && graph.bit_width(id) <= integer.bit_width() &&
               integer.is_signed() == graph.is_signed_integer(id);
    }

    if (name == "float" || name == "double") {
        auto const format{name == "float" ? FloatingPointFormat::Ieee754Binary32
                                          : FloatingPointFormat::Ieee754Binary64};
        return is_floating_point(id.kind()) && graph.floating_point_format(id) == format;
    }

    return name != "bool" && name != "char" && name != "void";
}
}

auto CppExport::representation(TypeId id) const -> Representation {
    auto const it{representations.find(id)};
    return it == representations.end() ? Representation{} : it->second;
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
                        ioj::Strings& strings,
                        TypeGraph const& graph,
                        Requests requests,
                        CppTypes& types,
                        TypeLayouts& layouts) -> DiagnosticId {
    post_targets = std::move(requests.post_targets);
    post_fragments = std::move(requests.post_fragments);

    representations.emplace(TypeId::make_boolean(), Representation{types.std.bool_, {}});

    for (auto const& [id, mapping] : requests.mappings) {
        if (mapping.alignment &&
            (id.kind() != TypeKind::Record || graph.records().packed[id.record().value()])) {
            return diagnostics.add<DiagnosticKind::InvalidMappedAlignment>(
                mapping.span, graph.name(id), "only ordinary records support alignment");
        }

        auto const name{strings.view(mapping.spelling)};
        std::vector<StringId> includes;
        if (mapping.header != StringId{}) {
            includes.push_back(mapping.header);
        }

        auto const type{types.intern(name.as_view(), includes)};
        auto const integer{native_integer(types, type)};
        if (!compatible_scalar(graph, id, name.as_view(), integer)) {
            return diagnostics.add<DiagnosticKind::ConflictingScalarDescriptionsForCppType>(
                mapping.span, mapping.spelling);
        }

        if (integer.is_valid()) {
            layouts.set_integer_storage(id, integer.bit_width() / 8);
        }

        if (mapping.alignment) {
            layouts.set_record_alignment(id, mapping.alignment);
        }

        representations.emplace(id, Representation{type, {}});
    }

    auto const header_count{requests.headers.size()};
    assert(header_count <= std::numeric_limits<std::uint32_t>::max());
    headers.reserve(header_count);
    for (auto& request : requests.headers) {
        HeaderId const group{static_cast<std::uint32_t>(headers.size())};
        auto& header{headers.emplace_back()};
        header.file = std::move(request.file);
        header.declarations = std::move(request.declarations);
        auto const path{strings.view(header.file.header)};
        header.include_path = strings.intern(module_include_path(path.as_view()));
        auto const scope{header.file.namespace_name};
        for (auto id : header.declarations) {
            auto const declaration{strings.view(graph.name(id))};
            auto name{pascal_case(declaration)};
            if (scope != StringId{}) {
                name = std::format("{}::{}", strings.view(scope), name);
            }

            representations.emplace(id, Representation{types.intern(name), group});
        }
    }

    for (auto target : post_targets) {
        if (owner(target) == HeaderId{}) {
            return diagnostics.add<DiagnosticKind::MissingCppOwner>({}, graph.name(target), "post");
        }
    }

    return {};
}
}
