#include <ioj/levels/authoring/level_definition_writer.h>

#include <ioj/levels/authoring/positional_inputs_writer.h>
#include <ioj/levels/entity_spawn_definition_reader.h>
#include <ioj/levels/entity_spawn_definition_writer.h>
#include <ioj/levels/mine_placements_writer.h>
#include <ioj/settings/entity_geometry_writer.h>
#include <ioj/world_aabb_writer.h>

#include <algorithm>
#include <format>
#include <string_view>

namespace ioj::levels::authoring {
auto serialize_entity_geometry(settings::EntityGeometry const& geometry) -> std::string {
    s7::SExprIR ir;
    auto const form{
        s7::RecordWriter<settings::EntityGeometry>::write(ir, geometry, "make-entity-geometry")};
    return std::format(
        R"SCM((import "Libraries/constructors.scm" (entity-geometry make-entity-geometry) mesh-bounds
  attachment-transform{})
(export entity-geometry)
(define entity-geometry {})
)SCM",
        geometry.fighter_launch_points.empty() ? "" : " launch-point",
        lispb::SExprRenderer{ir}.render(form));
}

namespace {
auto entity_form(s7::SExprIR& ir, EntitySpawnDefinition const& entity) -> s7::Expr {
    using Schema = s7::RecordSchema<EntitySpawnDefinition>;
    auto form{ir.form(Schema::tag)};
    s7::PropertyWriter writer{ir, form};
    EntitySpawnDefinition const defaults{};
    s7::RecordWriter<EntitySpawnDefinition>::properties(
        entity,
        &defaults,
        [&](std::string_view name, auto const& value, auto const* default_value) {
            auto const required{std::ranges::any_of(
                s7::TypeReader<EntitySpawnDefinition>::required,
                [name](auto index) { return Schema::field_names[index] == name; })};
            writer(name, value, required ? nullptr : default_value);
        });
    return form.build();
}
}

auto emit_editable_level_source(std::string_view scene_path) -> std::string {
    s7::SExprIR ir;
    auto const path{lispb::SExprRenderer{ir}.render(ir.string(std::string{scene_path}))};
    return std::format("(import {} (scene level-definition))\n(export level-definition)\n", path);
}

auto emit_editor_level_source(LevelInput const& level) -> std::string {
    s7::SExprIR ir;
    std::string constructors{"level entity"};
    auto form{ir.form("level")};
    s7::PropertyWriter writer{ir, form};
    writer("id", level.id);
    writer("title", level.title);
    writer("description", level.description);
    form.field("settings", ir.atom("game-settings"));
    auto const write_value{[&ir](auto const& value) { return s7::write(ir, value); }};
    form.optional_field("par-time", level.par_time, write_value);
    if (!level.unlock.empty()) {
        constructors += " level-completed";
        writer("unlock", level.unlock);
    }
    writer("player", level.player);
    if (level.camera) {
        constructors += " camera";
        writer("camera", *level.camera);
    }

    if (!level.static_collision.empty()) {
        constructors += " world-aabb";
    }

    writer("static-collision", level.static_collision);
    if (!level.mines.empty()) {
        constructors += " mine";
        writer("mines", level.mines);
    }
    if (!level.minefields.empty()) {
        constructors += " minefield";
        writer("minefields", level.minefields);
    }

    auto entities{ir.form("list")};
    for (auto const& entity : level.entities) {
        entities.add(entity_form(ir, entity));
    }
    form.field("entities", entities.build());
    return std::format(R"SCM((import "Libraries/constructors.scm" {})
(import "Settings/level-defaults.scm" game-settings)
(export scene)
(define scene {})
)SCM",
                       constructors,
                       lispb::SExprRenderer{ir}.render(form.build()));
}
}
