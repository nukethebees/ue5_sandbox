#pragma once
#include <lispb/diagnostics.h>
#include <lispb/schema/soa_types.h>

#include <string_view>

namespace lispb {
struct DeclarationHandle;
class Declarations;
class TypeGraph;
}

namespace lispb::detail {

auto resolve_soa_body(Diagnostics& diagnostics,
                      Declarations const& decls,
                      TypeGraph const& graph,
                      DeclarationHandle schema,
                      FunctionSchemaId function,
                      std::string_view ctx,
                      SoaBody& result) -> DiagnosticId;

}
