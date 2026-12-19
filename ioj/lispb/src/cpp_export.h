#pragma once
#include "cpp_requests.h"

#include <lispb/bit_layout.h>
#include <lispb/cpp/indices.h>
#include <lispb/declaration_indices.h>
#include <lispb/error_or.h>
#include <lispb/index.h>
#include <lispb/indexed_column.h>
#include <lispb/record_fields.h>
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

struct GroupFieldPath : RecordFieldPath {
    std::string accessor;
    TypeId logical_type;
};

struct ResolvedGroup {
    std::string view;
    std::string const_view;
    std::string unpack;
    std::vector<GroupFieldPath> fields;
};

struct ReaderInclude {
    StringId header;
    enum class Kind : std::uint8_t { custom, generated } kind;
};

struct BitFactory {
    std::string name;
    std::vector<BitGuard> guards;
    std::vector<BitPlacementId> inputs;
};

struct PackedProjection {
    std::vector<BitPlacementId> accessors;
    std::vector<BitFactory> factories;
};

enum class Use { ordinary, member, encoded, declaration, definition, complete };
auto function_use(SemanticModel const& semantic, TypeId owner, lispb::FunctionId function) -> Use;
auto parameter_use(Use function, bool has_default) -> Use;

struct ResolvedHeader {
    FileOptions file;
    StringId include_path;
    std::vector<TypeId> order;
    std::map<TypeId, LanguageKeyword> forwards;
};
using HeaderId = Index<ResolvedHeader>;

struct CppExport {
    struct Representation {
        CppTypeId type;
        HeaderId header;
    };

    std::map<TypeId, Representation> representations;
    IndexedColumn<ResolvedHeader, OneBasedIndex<HeaderId>> headers;
    std::map<TypeId, PackedProjection> packed;
    std::map<TypeId, std::vector<ResolvedGroup>> groups;
    std::map<TypeId, std::vector<ReaderInclude>> reader_includes;
    std::vector<TypeId> post_targets;
    std::vector<StringId> post_fragments;

    auto lower_type(CppTypes& types,
                    TypeExpression expression,
                    HeaderId owner = {},
                    Use use = Use::ordinary) const -> CppTypeId;
    auto representation(TypeId id) const -> Representation {
        auto const it{representations.find(id)};
        return it == representations.end() ? Representation{} : it->second;
    }
    auto owner(TypeId id) const -> HeaderId { return representation(id).header; }
    auto mapped(TypeId id) const -> bool {
        auto const rep{representation(id)};
        return rep.type.value && !rep.header.value;
    }
    auto boundary(BitPlacement const& p) const -> bool {
        return (p.flags.alternative() || p.type.kind() == LanguageKeyword::tagged_union) &&
               packed.contains(p.type);
    }
    auto addressable(BitPlacement const& p) const -> bool {
        return p.bits && ((p.type.kind() != LanguageKeyword::record &&
                           p.type.kind() != LanguageKeyword::tagged_union) ||
                          packed.contains(p.type));
    }
    auto hidden(BitLayout const& layout, BitPlacement const& placement) const -> bool;
    auto resolve(Diagnostics& diagnostics,
                 TypeGraph const& graph,
                 SemanticModel const& semantic,
                 Requests requests,
                 CppTypes& types) -> DiagnosticId;
};

auto storage_bits(BitLayout const& layout) -> std::uint32_t;
auto read_only(BitLayout const& layout, TypeId type, BitPlacement const& placement) -> bool;
auto project_packed(Diagnostics& diagnostics,
                    TypeGraph const& graph,
                    SemanticModel const& semantic,
                    CppExport& output) -> DiagnosticId;
}
