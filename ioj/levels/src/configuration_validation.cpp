#include <ioj/levels/configuration_validation.h>

#include <ioj/vector_value_math.h>

#include <format>

namespace ioj::levels {
void validate_entity_definitions(settings::EntityDefinitions const& definitions,
                                 std::string_view path,
                                 Diagnostics& errors) {
    if (!is_finite(definitions.turret.fire_point)) {
        errors.emplace_back(DiagnosticCode::InvalidNumber,
                            std::format("{}.turret.fire-point", path),
                            "Expected a finite fire point");
    }
}
}
