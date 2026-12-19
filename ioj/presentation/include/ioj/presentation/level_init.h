#pragma once

#include <ioj/gfx/explosion_configuration.h>
#include <ioj/gfx/starfield_settings.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/presentation_mode.h>
#include <ioj/presentation/column_views.h>
#include <ioj/presentation/entity_overlay_health_maximums.h>
#include <ioj/settings/presentation.h>
#include <ioj/sim/collision/collision_grid_spec.h>
#include <ioj/sim/entities/entity_type_radii.h>

#include <span>
#include <string_view>

namespace ioj::presentation {
struct LevelPresentationSetup {
    std::string_view source_path;
    levels::ControlContext control_context;
    levels::PresentationMode presentation_mode;
    settings::Presentation presentation;
    starfield::StarfieldSettings starfield;
    EntityOverlayHealthMaximums health_maximums;
    std::int32_t laser_reserve;
};

struct LevelInit {
    LevelPresentationSetup setup;
    sim::collision::CollisionGridSpec grid;
    sim::EntityTypeRadii radii;
    world_aabbs::ConstView static_bounds;
    std::span<ExplosionConfiguration const> explosion_configurations{};
};
}
