#pragma once

#include <lispb/error_or.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_types.h>

namespace lispb {
class TypeGraph;
}

namespace lispb::detail {

auto validate_manifest(Diagnostics& diagnostics,
                       Manifest const& manifest,
                       TypeGraph const& graph,
                       RecordTypes& records) -> ErrorOr<SoaBodies>;

} // namespace lispb::cpp::detail
