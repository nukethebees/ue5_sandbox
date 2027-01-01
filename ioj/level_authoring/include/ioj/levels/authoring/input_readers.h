#pragma once

#include <ioj/levels/authoring/identifier_reader.h>
#include <ioj/levels/logic_definition.h>
#include <ioj/require.h>
#include <ioj/s7/frequency_reader.h>
#include <ioj/s7/raw_node.h>
#include <ioj/s7/record_reader.h>
#include <ioj/s7/srgb_colour_reader.h>
#include <ioj/settings/player_presentation_reader.h>
#include <ioj/settings/presentation_styles_reader.h>
#include <ioj/settings/settings.h>
#include <ioj/settings/spark_range_reader.h>
#include <ioj/strings.h>

#include <string>

namespace ioj::s7 {
template <>
struct TypeReader<std::string> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode) -> std::string {
        require(ast.node(node).kind == NodeKind::String, "Expected a string");
        return std::string{ast.text(node)};
    }
};

template <>
struct TypeReader<RawNode> {
    static auto read(Ast const&, NodeIndex node, ReadMode) -> RawNode { return RawNode{node}; }
};

template <>
struct TypeReader<levels::LogicDefinition> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode mode, Strings& strings)
        -> levels::LogicDefinition;
};

}
