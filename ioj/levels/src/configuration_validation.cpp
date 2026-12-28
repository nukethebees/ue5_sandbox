#include <ioj/levels/configuration_validation.h>

#include <ioj/constrained_numbers.h>
#include <ioj/vector_value_math.h>

#include <cmath>
#include <cstddef>
#include <format>
#include <string>

namespace ioj::levels {
namespace {
auto field_path(std::string_view path, std::string_view field) -> std::string {
    return path.empty() ? std::string{field} : std::format("{}.{}", path, field);
}

void check_number(Diagnostics& errors,
                  std::string_view path,
                  std::string_view field,
                  bool valid,
                  std::string_view message) {
    if (!valid) {
        errors.emplace_back(
            DiagnosticCode::InvalidNumber, field_path(path, field), std::string{message});
    }
}

void check_finite(Diagnostics& errors, std::string_view path, std::string_view field, float value) {
    check_number(errors, path, field, std::isfinite(value), "Expected a finite number");
}
}

void validate_entity_definitions(settings::EntityDefinitions const& definitions,
                                 std::string_view path,
                                 Diagnostics& errors) {
    check_number(errors,
                 path,
                 "turret.fire-point",
                 is_finite(definitions.turret.fire_point),
                 "Expected a finite fire point");
}

void validate_configuration(settings::Settings const& settings,
                            std::string_view path,
                            Diagnostics& errors) {
    validate_entity_definitions(
        settings.entity_definitions, field_path(path, "entity-definitions"), errors);
    check_finite(errors, path, "turrets.detection-radius", settings.turrets.detection_radius);

    auto const& points{settings.entity_geometry.fighter_launch_points};
    auto const count{points.size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const& point{points[index]};
        if (!is_finite(point.position)) {
            errors.emplace_back(
                DiagnosticCode::InvalidNumber,
                field_path(
                    path, std::format("entity-geometry.fighter-launch-points[{}].position", index)),
                "Expected a finite launch position");
        }
        if (!is_finite(point.direction)) {
            errors.emplace_back(
                DiagnosticCode::InvalidNumber,
                field_path(
                    path,
                    std::format("entity-geometry.fighter-launch-points[{}].direction", index)),
                "Expected a finite launch direction");
        }
    }
}

void validate_minefield_radii(std::span<Minefield const> fields,
                              std::string_view path,
                              Diagnostics& errors) {
    auto const count{fields.size()};
    for (std::size_t index{}; index < count; ++index) {
        if (!NonNegativeFinite<float>::valid(fields[index].radius)) {
            errors.emplace_back(DiagnosticCode::InvalidNumber,
                                std::format("{}[{}].radius", path, index),
                                "Expected a finite nonnegative minefield radius");
        }
    }
}
}
