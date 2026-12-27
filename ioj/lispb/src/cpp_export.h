#pragma once
#include "cpp_requests.h"
#include <ioj/enum_array.h>

#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/index.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <string_view>
#include <vector>

namespace lispb {
class TypeGraph;
}

namespace lispb::cpp {
class CppTypes;

struct ResolvedHeader {
    FileOptions file;
    StringId include_path;
    std::vector<TypeId> declarations;
};
using HeaderId = Index<ResolvedHeader>;

struct TypeLayout {
    std::size_t size{};
    std::size_t alignment{};
};

struct CppExport {
    struct Representation {
        CppTypeId type;
        HeaderId header;
        TypeLayout layout{};
        std::size_t mapped_alignment{};
    };

    ioj::EnumArray<std::vector<Representation>, TypeKind> representations;
    std::vector<ResolvedHeader> headers;
    std::vector<TypeId> post_targets;
    std::vector<StringId> post_fragments;

    auto lower_type(CppTypes& types, TypeId id, HeaderId owner) const -> CppTypeId;
    auto representation(TypeId id) const -> Representation;
    auto owner(TypeId id) const -> HeaderId { return representation(id).header; }
    auto mapped(TypeId id) const -> bool {
        auto const rep{representation(id)};
        return rep.type != CppTypeId{} && rep.header == HeaderId{};
    }
    auto packed_owner(TypeGraph const& graph, TypeId type) const -> bool;
    auto resolve_layout(Diagnostics& diagnostics,
                        Strings const& strings,
                        TypeGraph const& graph,
                        CppTypes const& types,
                        TypeId id,
                        std::string_view context) -> ErrorOr<TypeLayout>;
    auto resolve(Diagnostics& diagnostics,
                 Strings& strings,
                 TypeGraph const& graph,
                 Requests requests,
                 CppTypes& types) -> DiagnosticId;
};
}
