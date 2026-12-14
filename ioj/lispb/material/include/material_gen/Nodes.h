#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <material_gen/Constants.h>
#include <material_gen/Customs.h>
#include <material_gen/Indices.h>
#include <material_gen/NodeKind.h>
#include <material_gen/NodeRange.h>
#include <material_gen/ParameterReferences.h>
#include <material_gen/ShaderCalls.h>
#include <material_gen/SourceSpan.h>
#include <material_gen/Textures.h>
#include <material_gen/Transforms.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <ranges>
#include <span>
#include <string_view>
#include <vector>

namespace lispb {
class Strings;
}

namespace material_synth {

using NodeResult = std::expected<NodeHandle, std::string_view>;

struct NamedInput {
    lispb::StringId name;
    lispb::LanguageKeyword declared_type;
    NodeHandle node;
};

class Nodes {
  public:
    auto add_expression(NodeKind kind, SourceSpan span, std::span<NodeHandle const> inputs = {})
        -> NodeResult;
    auto size() const -> std::size_t { return kinds_.size(); }
    auto kind(NodeHandle node) const -> NodeKind { return kinds_[node.value]; }
    auto type(NodeHandle node) const -> lispb::LanguageKeyword { return types_[node.value]; }
    auto span(NodeHandle node) const -> SourceSpan { return spans_[node.value]; }
    auto inputs(NodeHandle node) const -> std::span<NodeHandle const>;
    auto constant(NodeHandle node, std::size_t component) const -> double;
    auto texture_sampler_type(NodeHandle node) const -> lispb::LanguageKeyword;
    auto input_names(NodeHandle node) const -> std::span<lispb::StringId const>;
    auto handles() const {
        return std::views::iota(std::uint32_t{}, static_cast<std::uint32_t>(size())) |
               std::views::transform([](std::uint32_t index) { return NodeHandle{index}; });
    }
    auto parameter(NodeHandle node) const -> ParameterId;
    auto coordinate_index(NodeHandle node) const -> unsigned;
    auto instance_data_index(NodeHandle node) const -> unsigned;
    auto description(NodeHandle node) const -> lispb::StringId;
    auto code(NodeHandle node) const -> lispb::StringId;
    auto texture_path(NodeHandle node) const -> lispb::StringId;
    auto component_mask(NodeHandle node) const -> lispb::StringId;
    auto source_space(NodeHandle node) const -> lispb::LanguageKeyword;
    auto destination_space(NodeHandle node) const -> lispb::LanguageKeyword;
    auto scene_texture(NodeHandle node) const -> lispb::LanguageKeyword;
    auto shader_path(NodeHandle node) const -> lispb::StringId;
    auto shader_function(NodeHandle node) const -> lispb::StringId;
    auto add_constant(SourceSpan span, std::span<double const> values) -> NodeResult;
    auto add_parameter(lispb::LanguageKeyword type,
                       SourceSpan span,
                       ParameterId index,
                       lispb::LanguageKeyword sampler) -> NodeResult;
    auto add_texture_coordinate(SourceSpan span, std::uint64_t index) -> NodeResult;
    auto add_per_instance_custom_data(SourceSpan span, std::uint64_t index) -> NodeResult;
    auto add_texture_object(lispb::Strings const& strings,
                            SourceSpan span,
                            lispb::StringId path,
                            lispb::LanguageKeyword sampler) -> NodeResult;
    auto add_component_mask(lispb::Strings const& strings,
                            SourceSpan span,
                            NodeHandle input,
                            lispb::StringId mask) -> NodeResult;
    auto add_transform_position(SourceSpan span,
                                NodeHandle input,
                                lispb::LanguageKeyword source,
                                lispb::LanguageKeyword destination) -> NodeResult;
    auto add_scene_texture(SourceSpan span, lispb::LanguageKeyword texture) -> NodeResult;
    auto add_custom(lispb::Strings const& strings,
                    lispb::LanguageKeyword type,
                    SourceSpan span,
                    std::span<NamedInput const> inputs,
                    lispb::StringId description,
                    lispb::StringId code) -> NodeResult;
    auto add_shader_call(lispb::Strings const& strings,
                         lispb::LanguageKeyword type,
                         SourceSpan span,
                         std::span<NamedInput const> inputs,
                         lispb::StringId path,
                         lispb::StringId function) -> NodeResult;
  private:
    auto append(NodeKind kind,
                lispb::LanguageKeyword type,
                SourceSpan span,
                std::span<NodeHandle const> inputs,
                std::uint32_t payload) -> NodeHandle;
    auto named_edges(lispb::Strings const& strings, std::span<NamedInput const> inputs) const
        -> std::expected<std::vector<NodeHandle>, std::string_view>;
    auto save_input_names(std::span<NamedInput const> inputs) -> std::uint32_t;
    std::vector<NodeKind> kinds_;
    std::vector<lispb::LanguageKeyword> types_;
    std::vector<SourceSpan> spans_;
    std::vector<NodeRange> input_ranges_;
    std::vector<std::uint32_t> payloads_;
    std::vector<NodeHandle> inputs_;
    std::vector<lispb::StringId> input_names_;

    Constants constants_;
    ParameterReferences parameters_;
    Customs customs_;
    Textures textures_;
    Transforms transforms_;
    ShaderCalls shader_calls_;
};

}
