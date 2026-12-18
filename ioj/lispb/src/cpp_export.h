#pragma once
#include "cpp_requests.h"

#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/schema/bit_layout.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_expressions.h>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace lispb::cpp {
class CppTypes;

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
auto function_use(TypeGraph const& graph, TypeId owner, FunctionSchemaId function) -> Use;
auto parameter_use(Use function, bool has_default) -> Use;

struct CppExport {
    struct Representation {
        StringId spelling;
        StringId namespace_name;
        ModuleHandle module;
        CppTypeId type;
    };

    std::map<TypeId, Representation> representations;
    std::map<ModuleHandle, StringId> headers;
    std::map<ModuleHandle, std::map<TypeId, LanguageKeyword>> forwards;
    std::map<ModuleHandle, std::vector<TypeId>> order;
    std::map<TypeId, PackedProjection> packed;
    std::map<TypeId, std::vector<ResolvedGroup>> groups;
    std::map<TypeId, std::vector<ReaderInclude>> reader_includes;

    auto lower_type(CppTypes& types,
                    TypeExpression expression,
                    ModuleHandle owner = {},
                    Use use = Use::ordinary) const -> CppTypeId;
    auto spelling(TypeId id) const -> StringId { return representations.at(id).spelling; }
    auto module(TypeId id) const -> ModuleHandle { return representations.at(id).module; }
    auto mapped(TypeId id) const -> bool { return spelling(id).value && !module(id).value; }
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
                 Requests const& requests,
                 CppTypes& types) -> DiagnosticId;
};

auto storage_bits(BitLayout const& layout) -> std::uint32_t;
auto read_only(BitLayout const& layout, TypeId type, BitPlacement const& placement) -> bool;
auto project_packed(Diagnostics& diagnostics, TypeGraph const& graph, CppExport& output)
    -> DiagnosticId;
}
