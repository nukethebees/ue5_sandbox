#pragma once

#include <lispb/error_or.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/soa_types.h>

#include <map>

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::detail {

auto validate_manifest(Diagnostics& diagnostics,
                       Manifest const& manifest,
                       lispb::schema::TypeGraph const& graph,
                       std::map<DeclarationHandle, schema::RecordFields>& fields)
    -> ErrorOr<schema::SoaBodies>;

} // namespace lispb::cpp::detail
