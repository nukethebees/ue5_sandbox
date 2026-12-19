#pragma once
#include "cpp_requests.h"

#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/index.h>
#include <lispb/type_expressions.h>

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
    std::vector<TypeId> forwards;
};
using HeaderId = Index<ResolvedHeader>;

struct CppExport {
    struct Representation {
        CppTypeId type;
        HeaderId header;
    };

    std::vector<Representation> representations;
    std::vector<ResolvedHeader> headers;
    std::vector<TypeId> post_targets;
    std::vector<StringId> post_fragments;

    auto lower_type(TypeGraph const& graph,
                    CppTypes& types,
                    TypeExpression expression,
                    HeaderId owner = {}) const -> CppTypeId;
    auto representation(TypeGraph const& graph, TypeId id) const -> Representation;
    auto owner(TypeGraph const& graph, TypeId id) const -> HeaderId {
        return representation(graph, id).header;
    }
    auto mapped(TypeGraph const& graph, TypeId id) const -> bool {
        auto const rep{representation(graph, id)};
        return rep.type != CppTypeId{} && rep.header == HeaderId{};
    }
    auto packed_owner(TypeGraph const& graph, TypeId type) const -> bool;
    auto resolve(Diagnostics& diagnostics,
                 TypeGraph const& graph,
                 Requests requests,
                 CppTypes& types) -> DiagnosticId;
};

auto storage_bits(std::uint32_t bits) -> std::uint32_t;
}
