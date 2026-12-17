#pragma once
#include <lispb/diagnostics.h>
#include <lispb/schema/soa_types.h>

#include <string_view>
namespace lispb {
struct DeclarationHandle;

}

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::detail {

auto resolve_soa_body(Diagnostics& diagnostics,
                      schema::TypeGraph const& graph,
                      DeclarationHandle schema,
                      FunctionSchemaId function,
                      std::string_view ctx,
                      schema::SoaBody& result) -> DiagnosticId;

}
