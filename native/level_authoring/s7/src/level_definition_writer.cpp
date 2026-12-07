#include <ioj/levels/authoring/level_definition_writer.h>

#include <ioj/levels/authoring/positional_inputs_writer.h>
#include <ioj/levels/entity_spawn_definition_reader.h>
#include <ioj/levels/entity_spawn_definition_writer.h>
#include <ioj/s7/ast.h>
#include <ioj/settings/entity_geometry_writer.h>
#include <ioj/world_aabb_writer.h>

#include <algorithm>
#include <format>
#include <string_view>

namespace ioj::levels::authoring {
auto serialize_entity_geometry(settings::EntityGeometry const& geometry) -> std::string {
    return s7::serialize(geometry);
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

auto settings_form(s7::SExprIR& ir, s7::Ast const& ast, s7::NodeIndex node) -> s7::Expr {
    switch (ast.node(node).kind) {
        case s7::NodeKind::List: {
            auto children{ast.children(node)};
            if (!children.empty() && ast.node(children.front()).kind == s7::NodeKind::Keyword) {
                auto form{ir.form(ast.text(children.front()))};
                for (auto const child : children.subspan(1)) {
                    form.add(settings_form(ir, ast, child));
                }
                return form.build();
            }
            auto form{ir.form("list")};
            for (auto const child : children) {
                form.add(settings_form(ir, ast, child));
            }
            return form.build();
        }
        case s7::NodeKind::Keyword:
            return ir.atom(std::format(":{}", ast.text(node)));
        case s7::NodeKind::Symbol:
            return ir.form("string->symbol", {ir.string(ast.text(node))}).build();
        case s7::NodeKind::String:
            return ir.string(ast.text(node));
        case s7::NodeKind::Boolean:
            return s7::write(ir, ast.boolean(node));
        case s7::NodeKind::Integer:
            return ir.atom(ast.integer(node));
        case s7::NodeKind::Real:
            return s7::write(ir, ast.real(node));
        case s7::NodeKind::Ratio: {
            auto const ratio{ast.ratio(node)};
            return ir.atom(std::format("{}/{}", ratio.numerator, ratio.denominator));
        }
    }
    std::unreachable();
}
}

auto emit_editor_level_source(LevelInput const& level, s7::Ast const* saved_scene) -> std::string {
    s7::SExprIR ir;
    auto form{ir.form("level")};
    s7::PropertyWriter writer{ir, form};
    writer("id", level.id);
    writer("title", level.title);
    writer("description", level.description);
    auto const write_value{[&ir](auto const& value) { return s7::write(ir, value); }};
    form.optional_field("par-time", level.par_time, write_value);
    if (level.initial_game_arena_mib != 0) {
        writer("initial-game-arena-mib", level.initial_game_arena_mib);
    }

    if (!level.unlock.empty()) {
        writer("unlock", level.unlock);
    }
    writer("player", level.player);
    form.optional_field("camera", level.camera, write_value);

    writer("static-collision", level.static_collision);

    auto entities{ir.form("list")};
    for (auto const& entity : level.entities) {
        entities.add(entity_form(ir, entity));
    }
    form.field("entities", entities.build());
    auto settings{ir.form("settings").build()};
    if (saved_scene) {
        auto const fields{saved_scene->children(saved_scene->root)};
        for (std::size_t i{1}; i < fields.size(); i += 2) {
            if (saved_scene->text(fields[i]) == "settings") {
                settings = settings_form(ir, *saved_scene, fields[i + 1]);
                break;
            }
        }
    }
    form.field("settings", settings);
    return std::format("(export scene)\n(define scene {})\n",
                       lispb::codegen::sexpr::SExprRenderer{ir}.render(form.build()));
}
}
