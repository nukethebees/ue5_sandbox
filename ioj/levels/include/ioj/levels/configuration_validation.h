#pragma once

#include <ioj/levels/diagnostics.h>
#include <ioj/settings/entity_definitions.h>

#include <string_view>

namespace ioj::levels {
void validate_entity_definitions(settings::EntityDefinitions const& definitions,
                                 std::string_view path,
                                 Diagnostics& errors);
}
