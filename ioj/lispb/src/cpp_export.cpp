#include "cpp_export.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/integer_type.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/records.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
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

auto compatible_scalar(TypeGraph const& graph, TypeId id, CppTypes const& types, CppTypeId type)
    -> bool {
    auto const integer{native_integer(types, type)};
    if (integer.is_valid()) {
        return id.kind() == TypeKind::IntegerScalar &&
               graph.bit_width(id) <= bit_count(integer.width()) &&
               integer.is_signed() == graph.is_signed_integer(id);
    }

    auto const name{types.spelling(type)};
    if (name == "float" || name == "double") {
        auto const format{name == "float" ? FloatingPointFormat::Ieee754Binary32
                                          : FloatingPointFormat::Ieee754Binary64};
        return id.kind() == TypeKind::FloatingPointScalar &&
               graph.floating_point_format(id) == format;
    }

    return name != "bool" && name != "char" && name != "void";
}

auto scalar_layout(std::size_t bytes) -> TypeLayout {
    return {bytes, bytes};
}

auto align_size(std::size_t& size, std::size_t alignment) -> bool {
    auto const mask{alignment - 1};
    if (size > std::numeric_limits<std::size_t>::max() - mask) {
        return false;
    }

    size = (size + mask) & ~mask;
    return true;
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

auto CppExport::resolve_layout(Diagnostics& diagnostics,
                               Strings const& strings,
                               TypeGraph const& graph,
                               CppTypes const& types,
                               TypeId id,
                               std::string_view context) -> ErrorOr<TypeLayout> {
    using Result = ErrorOr<TypeLayout>;
    if (is_fundamental_integer(id.kind()) || id.kind() == TypeKind::FloatingPoint) {
        return scalar_layout(storage_bits(graph.bit_width(id)) / 8);
    }

    auto& rep{representations[id.kind()][id.metadata_row()]};
    if (rep.layout.size) {
        return rep.layout;
    }

    auto const unsupported = [&](std::string_view reason) {
        return err<Result>(diagnostics.add<DiagnosticKind::UnsupportedPhysicalLayout>(
            {}, context, std::format("'{}' {}", strings.view(graph.name(id)), reason)));
    };
    auto const dependency = [&](TypeId child) {
        return resolve_layout(diagnostics, strings, graph, types, child, context);
    };

    constexpr auto max_size{std::numeric_limits<std::size_t>::max()};
    switch (id.kind()) {
        case TypeKind::Boolean:
            rep.layout = {1, 1};
            break;
        case TypeKind::EnumArray: {
            auto const& arrays{graph.enum_arrays()};
            auto const row{id.enum_array().value()};
            auto const count{graph.enums().values(arrays.index_type[row]).size()};
            auto const element{dependency(arrays.value_type[row])};
            RETURN_IF_ERROR(element);
            if (!count || count > max_size / element->size) {
                return unsupported("has an unrepresentable array size");
            }

            rep.layout = {count * element->size, element->alignment};
            break;
        }
        case TypeKind::Record:
            if (!graph.records().packed[id.record().value()]) {
                TypeLayout record{0, 1};
                for (auto member : graph.records().members(id)) {
                    auto const field{dependency(graph.records().member_type[member])};
                    RETURN_IF_ERROR(field);
                    if (!align_size(record.size, field->alignment) ||
                        record.size > max_size - field->size) {
                        return unsupported("has an unrepresentable member extent");
                    }

                    record.size += field->size;
                    record.alignment = std::max(record.alignment, field->alignment);
                }

                if (rep.mapped_alignment) {
                    if (rep.mapped_alignment < record.alignment) {
                        return err<Result>(diagnostics.add<DiagnosticKind::InvalidMappedAlignment>(
                            {},
                            graph.name(id),
                            std::format("natural alignment is {} bytes", record.alignment)));
                    }

                    record.alignment = rep.mapped_alignment;
                }

                record.size = std::max(record.size, std::size_t{1});
                if (!align_size(record.size, record.alignment)) {
                    return unsupported("has an unrepresentable padded size");
                }

                rep.layout = record;
                break;
            }
            [[fallthrough]];
        case TypeKind::IntegerScalar:
        case TypeKind::FloatingPointScalar:
        case TypeKind::Enumeration:
        case TypeKind::TaggedUnion: {
            if (id.kind() == TypeKind::IntegerScalar && mapped(id)) {
                auto const integer{native_integer(types, rep.type)};
                if (integer.is_valid()) {
                    rep.layout =
                        scalar_layout(static_cast<std::size_t>(bit_count(integer.width())) / 8);
                    break;
                }
            }

            auto const bits{graph.bit_width(id)};
            if (!bits || bits > 64) {
                return unsupported("requires an encoding between 1 and 64 bits");
            }

            rep.layout = scalar_layout(storage_bits(bits) / 8);
            break;
        }
        case TypeKind::Table:
            return unsupported("is a table and cannot be stored by value");
        default:
            return unsupported("has no physical representation");
    }

    return rep.layout;
}

auto CppExport::resolve(Diagnostics& diagnostics,
                        Strings& strings,
                        TypeGraph const& graph,
                        Requests requests,
                        CppTypes& types) -> DiagnosticId {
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
        if (!compatible_scalar(graph, id, types, type)) {
            return diagnostics.add<DiagnosticKind::ConflictingScalarDescriptionsForCppType>(
                mapping.span, name);
        }

        auto const row{id.metadata_row()};
        assert(row < representations[id.kind()].size());
        representations[id.kind()][row] = {
            .type = type, .header = {}, .mapped_alignment = mapping.alignment};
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
