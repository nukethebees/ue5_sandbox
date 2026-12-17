#pragma once

#include <lispb/diagnostics.h>
#include <lispb/schema/soa_types.h>
namespace lispb {
struct DeclarationHandle;
struct ModuleHandle;
}
namespace lispb::schema {
class TypeGraph;
}

namespace lispb::detail {
auto resolve_soa_body(Diagnostics& diagnostics,
                      schema::TypeGraph const& graph,
                      ModuleHandle module,
                      DeclarationHandle schema,
                      FunctionSchemaId function,
                      schema::SoaBody& result) -> DiagnosticId;

}
