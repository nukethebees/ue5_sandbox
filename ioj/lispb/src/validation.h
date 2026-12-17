#pragma once

#include <lispb/error_or.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/soa_types.h>

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::detail {

auto validate_manifest(Diagnostics& diagnostics,
                       Manifest const& manifest,
                       lispb::schema::TypeGraph const& graph) -> ErrorOr<schema::SoaBodies>;

} // namespace lispb::cpp::detail
