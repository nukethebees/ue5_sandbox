#pragma once
#include "cpp_requests.h"

#include <lispb/cpp/indices.h>
#include <lispb/declaration_indices.h>
#include <lispb/error_or.h>
#include <lispb/index.h>
#include <lispb/indexed_column.h>
#include <lispb/type_expressions.h>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace lispb {
class SemanticModel;
class TypeGraph;
}

namespace lispb::cpp {
class CppTypes;

struct ReaderInclude {
    StringId header;
    enum class Kind : std::uint8_t { custom, generated } kind;
};

struct ResolvedHeader {
    FileOptions file;
    StringId include_path;
    std::vector<TypeId> order;
    std::vector<TypeId> forwards;
};
using HeaderId = Index<ResolvedHeader>;

struct CppExport {
    struct Representation {
        CppTypeId type;
        HeaderId header;
    };

    std::map<TypeId, Representation> representations;
    IndexedColumn<ResolvedHeader, OneBasedIndex<HeaderId>> headers;
    std::map<TypeId, std::vector<ReaderInclude>> reader_includes;
    std::vector<TypeId> post_targets;
    std::vector<StringId> post_fragments;

    auto lower_type(CppTypes& types, TypeExpression expression, HeaderId owner = {}) const
        -> CppTypeId;
    auto representation(TypeId id) const -> Representation {
        auto const it{representations.find(id)};
        return it == representations.end() ? Representation{} : it->second;
    }
    auto owner(TypeId id) const -> HeaderId { return representation(id).header; }
    auto mapped(TypeId id) const -> bool {
        auto const rep{representation(id)};
        return rep.type.value && !rep.header.value;
    }
    auto packed_owner(TypeGraph const& graph, TypeId type) const -> bool;
    auto resolve(Diagnostics& diagnostics,
                 TypeGraph const& graph,
                 SemanticModel const& semantic,
                 Requests requests,
                 CppTypes& types) -> DiagnosticId;
};

auto storage_bits(std::uint32_t bits) -> std::uint32_t;
}
