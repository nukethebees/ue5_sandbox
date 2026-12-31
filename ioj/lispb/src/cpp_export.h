#pragma once
#include "cpp_requests.h"
#include <ioj/index.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/type_id.h>

#include <map>
#include <vector>

namespace lispb {
class TypeGraph;
class TypeLayouts;
}

namespace lispb::cpp {
class CppTypes;

struct ResolvedHeader {
    FileOptions file;
    StringId include_path;
    std::vector<TypeId> declarations;
};
using HeaderId = ioj::Index<ResolvedHeader>;

struct CppExport {
    struct Representation {
        CppTypeId type;
        HeaderId header;
    };

    std::map<TypeId, Representation> representations;
    ioj::VirtualArray<ResolvedHeader> headers;
    ioj::VirtualArray<TypeId> post_targets;
    ioj::VirtualArray<StringId> post_fragments;

    auto lower_type(CppTypes& types, TypeId id, HeaderId owner) const -> CppTypeId;
    auto representation(TypeId id) const -> Representation;
    auto owner(TypeId id) const -> HeaderId { return representation(id).header; }
    auto mapped(TypeId id) const -> bool {
        auto const rep{representation(id)};
        return rep.type != CppTypeId{} && rep.header == HeaderId{};
    }
    auto packed_owner(TypeGraph const& graph, TypeId type) const -> bool;
    auto resolve(Diagnostics& diagnostics,
                 ioj::Strings& strings,
                 TypeGraph const& graph,
                 Requests requests,
                 CppTypes& types,
                 TypeLayouts& layouts) -> DiagnosticId;
};
}
