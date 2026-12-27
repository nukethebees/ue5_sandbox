#pragma once

#include <ioj/expected.h>
#include <ioj/gfx/starfield_settings_reader.h>
#include <ioj/levels/authoring/identifier_reader.h>
#include <ioj/levels/logic_definition.h>
#include <ioj/s7/frequency_reader.h>
#include <ioj/s7/raw_node.h>
#include <ioj/s7/record_reader.h>
#include <ioj/settings/capital_presentation_reader.h>
#include <ioj/settings/entity_definitions_reader.h>
#include <ioj/settings/entity_overlay_reader.h>
#include <ioj/settings/explosion_effect_reader.h>
#include <ioj/settings/geometry_shapes_reader.h>
#include <ioj/settings/laser_presentation_reader.h>
#include <ioj/settings/player_presentation_reader.h>
#include <ioj/settings/presentation_styles_reader.h>
#include <ioj/settings/settings.h>
#include <ioj/settings/spark_settings_reader.h>
#include <ioj/settings/turret_presentation_reader.h>
#include <ioj/sim/capital_ships/capital_ship_sim_config_reader.h>
#include <ioj/sim/collision/overlap_response_config_reader.h>
#include <ioj/sim/fighters/fighter_sim_config_reader.h>
#include <ioj/sim/player/player_sim_config_reader.h>
#include <ioj/sim/turrets/turret_sim_config_reader.h>

namespace ioj::s7 {
template <>
struct TypeReader<RawNode> {
    static auto read(Ast const&, NodeIndex node, std::string_view, ReadMode)
        -> ReadResult<RawNode> {
        return ioj::ok<ReadResult<RawNode>>(node);
    }
};

// Capture per-entry failures so catalogs retain successfully decoded siblings.
template <typename T>
struct TypeReader<ReadResult<T>> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<ReadResult<T>> {
        return ioj::ok<ReadResult<ReadResult<T>>>(s7::read<T>(ast, node, path, mode));
    }
};

template <>
struct TypeReader<levels::LogicDefinition> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<levels::LogicDefinition>;
};

}
