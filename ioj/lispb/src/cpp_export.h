#pragma once
#include "cpp_requests.h"
#include <ioj/enum_array.h>

#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/index.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_id.h>

#include <set>
#include <vector>

namespace lispb {
class Interpreter;
class TypeGraph;
}

namespace lispb::cpp {
class CppTypes;

auto analyze_map(Diagnostics& diagnostics,
                 Tokens const& tokens,
                 Forms const& forms,
                 ModuleId module,
                 FormId form,
                 Interpreter const& interpreter,
                 Requests& requests,
                 std::set<TypeId>& assigned) -> DiagnosticId;
auto analyze_header(Diagnostics& diagnostics,
                    Tokens const& tokens,
                    Forms const& forms,
                    ModuleId module,
                    FormId form,
                    Interpreter const& interpreter,
                    Requests& requests,
                    std::set<TypeId>& assigned) -> DiagnosticId;
auto analyze_post(Diagnostics& diagnostics,
                  Tokens const& tokens,
                  Forms const& forms,
                  ModuleId module,
                  FormId form,
                  Interpreter const& interpreter,
                  Requests& requests) -> DiagnosticId;

struct ResolvedHeader {
    FileOptions file;
    StringId include_path;
    std::vector<TypeId> declarations;
};
using HeaderId = Index<ResolvedHeader>;

struct CppExport {
    struct Representation {
        CppTypeId type;
        HeaderId header;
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
    auto resolve(Diagnostics& diagnostics,
                 TypeGraph const& graph,
                 Requests requests,
                 CppTypes& types) -> DiagnosticId;
};

auto storage_bits(std::uint32_t bits) -> std::uint32_t;
}
