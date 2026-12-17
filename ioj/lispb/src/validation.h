#pragma once

#include <lispb/error_or.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/soa_types.h>

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::detail {

// Validate authored and registered domains before constructing semantic integer definitions.
auto validate_integer_domains(Diagnostics& diagnostics,
                              Manifest const& manifest,
                              lispb::schema::TypeGraph const& graph) -> DiagnosticId;
auto validate_manifest(Diagnostics& diagnostics,
                       Manifest const& manifest,
                       lispb::schema::TypeGraph const& graph) -> ErrorOr<schema::SoaBodies>;

} // namespace lispb::cpp::detail
