#include <ioj/levels/authoring/level_definition_writer.h>

#include <ioj/levels/authoring/identifier_writer.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/levels/entity_spawn_definition_reader.h>
#include <ioj/s7/writer.h>
#include <ioj/settings/entity_geometry.h>

#include <lispb/syntax/sexpr_renderer.h>

#include <algorithm>
#include <format>
#include <string_view>

namespace ioj::levels::authoring {
auto serialize_entity_geometry(settings::EntityGeometry const& geometry) -> std::string {
    s7::SExprIR ir;
    auto const form{s7::write(ir, geometry, "make-entity-geometry")};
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
    EntitySpawnDefinition const defaults{};
    s7::for_each_record_field(
        [&](std::string_view name, auto const& value, auto const& original) {
            auto const required{std::ranges::any_of(
                s7::TypeReader<EntitySpawnDefinition>::required,
                [name](auto index) { return Schema::field_names[index] == name; })};
            if (required || value != original) {
                using s7::write;
                form.field(name, write(ir, value));
            }
        },
        entity,
        defaults);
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
    if (!level.id.empty()) {
        form.field("id", write(ir, level.id));
    }
    form.field("title", s7::write(ir, level.title));
    form.field("description", s7::write(ir, level.description));
    form.field("settings", ir.atom("game-settings"));
    auto const write_value{[&ir](auto const& value) { return s7::write(ir, value); }};
    form.optional_field("par-time", level.par_time, write_value);
    if (!level.unlock.empty()) {
        constructors += " level-completed";
        form.field("unlock", s7::write(ir, level.unlock));
    }
    if (!level.player.empty()) {
        form.field("player", write(ir, level.player));
    }
    if (level.camera) {
        constructors += " camera";
        form.field("camera", s7::write(ir, *level.camera));
    }

    if (!level.static_collision.empty()) {
        constructors += " world-aabb";
    }

    form.field("static-collision", s7::write(ir, level.static_collision));
    if (!level.mines.empty()) {
        constructors += " mine";
        form.field("mines", s7::write(ir, level.mines));
    }
    if (!level.minefields.empty()) {
        constructors += " minefield";
        form.field("minefields", s7::write(ir, level.minefields));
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
