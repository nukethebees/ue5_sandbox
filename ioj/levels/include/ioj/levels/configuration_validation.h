#pragma once

#include <ioj/levels/diagnostics.h>
#include <ioj/settings/entity_definitions.h>
#include <ioj/settings/settings.h>

#include <string_view>

namespace ioj::levels {
void validate_entity_definitions(settings::EntityDefinitions const& definitions,
                                 std::string_view path,
                                 Diagnostics& errors);
void validate_configuration(settings::Settings const& settings,
                            std::string_view path,
                            Diagnostics& errors);
}
