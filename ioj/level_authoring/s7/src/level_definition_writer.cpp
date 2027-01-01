#include <ioj/levels/authoring/level_definition_writer.h>

#include <ioj/levels/authoring/identifier_writer.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/s7/writer.h>
#include <ioj/string_storage.h>
#include <ioj/strings.h>

#include <bee/sexpr_renderer.h>

#include <format>
#include <string_view>

namespace ioj::levels::authoring {
namespace {
auto entity_form(s7::SExprIR& ir, EntitySpawnDefinition const& entity, Strings const& strings)
    -> s7::Expr {
    using Schema = s7::RecordSchema<EntitySpawnDefinition>;
    auto form{ir.form(Schema::tag)};
    EntitySpawnDefinition const defaults{};
    s7::for_each_record_field(
        [&](std::string_view name, auto const& value, auto const& original) {
            if (name == "archetype" || name == "team" || name == "position" || value != original) {
                using s7::write;
                if constexpr (requires { write(ir, value, strings); }) {
                    form.field(name, write(ir, value, strings));
                } else {
                    form.field(name, write(ir, value));
                }
            }
        },
        entity,
        defaults);
    return form.build();
}
}

auto emit_editable_level_source(std::string_view scene_path) -> std::string {
    s7::SExprIR ir;
    StringStorage output;
    auto const path{bee::SExprRenderer{ir}.render(output, ir.string(scene_path))};
    return std::format("(import {} (scene level-definition))\n(export level-definition)\n", path);
}

auto emit_editor_level_source(LevelInput const& level, Strings const& strings) -> std::string {
    s7::SExprIR ir;
    std::string constructors{"level entity"};
    auto form{ir.form("level")};
    if (!level.id.empty()) {
        form.field("id", write(ir, level.id));
    }
    form.field("settings", ir.atom("game-settings"));
    if (!level.unlock.empty()) {
        constructors += " level-completed";
        form.field("unlock", s7::write(ir, level.unlock));
    }
    if (!level.player.empty()) {
        form.field("player", write(ir, level.player, strings));
    }
    if (level.camera) {
        constructors += " camera";
        auto targets{ir.form("list")};
        for (auto id : level.camera->target_entity_ids) {
            targets.add(write(ir, id, strings));
        }
        auto camera{ir.form("camera")};
        camera.field("target-entity-ids", targets.build());
        camera.field("offset-direction", s7::write(ir, level.camera->offset_direction));
        camera.field("distance", s7::write(ir, level.camera->distance));
        form.field("camera", camera.build());
    }
    if (!level.mines.empty()) {
        constructors += " mine-placement";
        form.field("mines", s7::write(ir, level.mines));
    }
    if (!level.minefields.empty()) {
        constructors += " minefield";
        form.field("minefields", s7::write(ir, level.minefields));
    }

    auto entities{ir.form("list")};
    for (auto const& entity : level.entities) {
        entities.add(entity_form(ir, entity, strings));
    }
    form.field("entities", entities.build());
    StringStorage output;
    return std::format(R"SCM((import "Libraries/constructors.scm" {})
(import "Settings/level-defaults.scm" game-settings)
(export scene)
(define scene {})
)SCM",
                       constructors,
                       bee::SExprRenderer{ir}.render(output, form.build()));
}
}
