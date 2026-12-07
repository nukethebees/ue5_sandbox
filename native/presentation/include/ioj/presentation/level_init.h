#pragma once

#include <ioj/gfx/starfield_settings.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/presentation_mode.h>
#include <ioj/presentation/column_views.h>
#include <ioj/presentation/entity_overlay_health_maximums.h>
#include <ioj/settings/presentation.h>
#include <ioj/settings/video_settings.h>
#include <ioj/sim/collision/collision_grid_spec.h>
#include <ioj/sim/entities/entity_type_radii.h>
#include <ioj/sim/levels/hud_settings.h>
#include <ioj/transform3d.h>

#include <cstddef>
#include <optional>
#include <string_view>

namespace ioj::presentation {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelPresentationSetup {
    std::string_view source_path;
    levels::ControlContext control_context;
    levels::PresentationMode presentation_mode;
    settings::Presentation presentation;
    VideoSettingsBitOptions video_options{};
    sim::HudSettings hud;
    starfield::Settings starfield;
    EntityOverlayHealthMaximums health_maximums;
    std::int32_t laser_reserve;
    double observer_deposit_zone_radius{};
    std::optional<Transform3d> camera{};
    std::size_t authored_repair_craft_count{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

struct LevelInit {
    LevelPresentationSetup setup;
    sim::collision::CollisionGridSpec grid;
    sim::EntityTypeRadii radii;
    world_aabbs::ConstView static_bounds;
};
}
