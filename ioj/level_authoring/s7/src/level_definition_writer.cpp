#include <ioj/levels/authoring/level_definition_writer.h>

#include <ioj/levels/authoring/positional_inputs_writer.h>
#include <ioj/levels/entity_spawn_definition_reader.h>
#include <ioj/levels/entity_spawn_definition_writer.h>
#include <ioj/levels/mine_placements_writer.h>
#include <ioj/settings/entity_geometry_writer.h>
#include <ioj/settings/settings_values_writer.h>
#include <ioj/world_aabb_writer.h>

#include <algorithm>
#include <format>
#include <string_view>
#include <type_traits>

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

template <typename T>
void append_record_branches(std::string& source, T const& record, std::size_t indent) {
    s7::RecordWriter<T>::properties(
        record, nullptr, [&](std::string_view key, auto const& member, auto const*) {
            auto const branch{[&](auto const& nested) {
                source += '\n';
                source.append(indent, ' ');
                source += std::format("(:{}", key);
                append_record_branches(source, nested, indent + 2);
                source += ')';
            }};
            using Member = std::remove_cvref_t<decltype(member)>;
            if constexpr (requires { s7::RecordSchema<Member>::field_names; }) {
                branch(member);
            } else if constexpr (requires { member.ref(); }) {
                using Value = std::remove_cvref_t<decltype(member.ref())>;
                if constexpr (requires { s7::RecordSchema<Value>::field_names; }) {
                    branch(member.ref());
                }
            }
        });
}
}

auto emit_editable_level_source(std::string_view scene_path) -> std::string {
    s7::SExprIR ir;
    auto const path{lispb::SExprRenderer{ir}.render(ir.string(std::string{scene_path}))};
    std::string branches;
    append_record_branches(branches, settings::Settings{}, 4);
    return std::format(R"SCM((import {} (scene level-definition))
(import "Settings/level-defaults.scm" game-settings)
(export level-definition)

(record-set! level-definition :settings
  (copy-with game-settings{}))

(record-set! level-definition :logic (logic))
)SCM",
                       path,
                       branches);
}

auto emit_editor_level_source(LevelInput const& level) -> std::string {
    s7::SExprIR ir;
    auto form{ir.form("level")};
    s7::PropertyWriter writer{ir, form};
    writer("id", level.id);
    writer("title", level.title);
    writer("description", level.description);
    auto const write_value{[&ir](auto const& value) { return s7::write(ir, value); }};
    form.optional_field("par-time", level.par_time, write_value);
    if (!level.unlock.empty()) {
        writer("unlock", level.unlock);
    }
    writer("player", level.player);
    form.optional_field("camera", level.camera, write_value);

    writer("static-collision", level.static_collision);
    if (!level.mines.empty()) {
        writer("mines", level.mines);
    }
    if (!level.minefields.empty()) {
        writer("minefields", level.minefields);
    }

    auto entities{ir.form("list")};
    for (auto const& entity : level.entities) {
        entities.add(entity_form(ir, entity));
    }
    form.field("entities", entities.build());
    return std::format("(export scene)\n(define scene {})\n",
                       lispb::SExprRenderer{ir}.render(form.build()));
}
}
