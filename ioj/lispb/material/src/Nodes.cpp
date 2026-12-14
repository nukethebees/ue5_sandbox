#include <material_gen/Nodes.h>

#include <lispb/identifier_spelling.h>
#include <lispb/strings.h>
#include <material_gen/material_type_rules.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace material_synth {

using lispb::LanguageKeyword;

auto Nodes::append(NodeKind kind,
                   lispb::LanguageKeyword type,
                   SourceSpan span,
                   std::span<NodeHandle const> inputs,
                   std::uint32_t payload) -> NodeHandle {
    auto const handle{NodeHandle{static_cast<std::uint32_t>(size())}};
    kinds_.push_back(kind);
    types_.push_back(type);
    spans_.push_back(span);
    input_ranges_.push_back(
        {static_cast<std::uint32_t>(inputs_.size()), static_cast<std::uint32_t>(inputs.size())});
    inputs_.insert(inputs_.end(), inputs.begin(), inputs.end());
    payloads_.push_back(payload);
    return handle;
}

auto Nodes::add_expression(NodeKind kind, SourceSpan span, std::span<NodeHandle const> inputs)
    -> NodeResult {
    auto const node_count{size()};
    if (std::ranges::any_of(inputs,
                            [node_count](NodeHandle input) { return input.value >= node_count; })) {
        return std::unexpected{"node input must reference an earlier valid node"};
    }

    auto const scalar{[this](NodeHandle input) { return type(input) == LanguageKeyword::float_; }};
    switch (kind) {
        case NodeKind::add:
        case NodeKind::subtract:
        case NodeKind::multiply:
        case NodeKind::divide: {
            if (inputs.size() < 2 ||
                ((kind == NodeKind::subtract || kind == NodeKind::divide) && inputs.size() != 2)) {
                return std::unexpected{"invalid number of arithmetic operands"};
            }
            auto result_type{LanguageKeyword::float_};
            for (auto const input : inputs) {
                auto const promoted{promote_value_types(result_type, type(input))};
                if (!promoted) {
                    return std::unexpected{
                        "arithmetic operands must be compatible scalar/vector values"};
                }
                result_type = *promoted;
            }
            return append(kind, result_type, span, inputs, 0);
        }
        case NodeKind::lerp: {
            if (inputs.size() != 3) {
                return std::unexpected{"lerp requires three operands"};
            }
            auto const promoted{promote_value_types(type(inputs[0]), type(inputs[1]))};
            if (!promoted || (!scalar(inputs[2]) && type(inputs[2]) != *promoted)) {
                return std::unexpected{"lerp operands are not compatible"};
            }
            return append(kind, *promoted, span, inputs, 0);
        }
        case NodeKind::saturate:
            if (inputs.size() != 1 || !lispb::is_material_numeric_type(type(inputs.front()))) {
                return std::unexpected{"saturate requires one numeric operand"};
            }
            return append(kind, type(inputs.front()), span, inputs, 0);
        case NodeKind::step:
        case NodeKind::sine:
        case NodeKind::cosine:
            if (inputs.size() != (kind == NodeKind::step ? 2u : 1u) ||
                !std::ranges::all_of(inputs, scalar)) {
                return std::unexpected{"invalid scalar operands"};
            }
            return append(kind, LanguageKeyword::float_, span, inputs, 0);
        case NodeKind::sample:
            if (inputs.size() != 2 || type(inputs[0]) != LanguageKeyword::texture ||
                type(inputs[1]) != LanguageKeyword::float2) {
                return std::unexpected{"sample requires arguments (texture, float2)"};
            }
            return append(kind, LanguageKeyword::float4, span, inputs, 0);
        case NodeKind::vector_constructor: {
            auto const vector_type{numeric_type(inputs.size())};
            if (!vector_type || inputs.size() < 2 || !std::ranges::all_of(inputs, scalar)) {
                return std::unexpected{"vector constructor requires two to four scalar components"};
            }
            return append(kind, *vector_type, span, inputs, 0);
        }
        case NodeKind::time:
        case NodeKind::world_position:
        case NodeKind::object_position:
        case NodeKind::pixel_normal:
        case NodeKind::vertex_normal:
        case NodeKind::camera_vector:
        case NodeKind::camera_position:
        case NodeKind::vertex_color: {
            if (!inputs.empty()) {
                return std::unexpected{"standard material value requires no operands"};
            }
            auto const result_type{kind == NodeKind::time           ? LanguageKeyword::float_
                                   : kind == NodeKind::vertex_color ? LanguageKeyword::float4
                                                                    : LanguageKeyword::float3};
            return append(kind, result_type, span, {}, 0);
        }
        default:
            return std::unexpected{"unsupported material expression kind"};
    }
}

auto Nodes::named_edges(lispb::Strings const& strings, std::span<NamedInput const> inputs) const
    -> std::expected<std::vector<NodeHandle>, std::string_view> {
    std::set<lispb::StringId> names;
    std::vector<NodeHandle> edges;
    edges.reserve(inputs.size());
    auto const node_count{size()};
    for (auto const& input : inputs) {
        if (input.node.value >= node_count || type(input.node) != input.declared_type ||
            !lispb::is_identifier_spelling(strings.view(input.name)) ||
            !names.insert(input.name).second) {
            return std::unexpected{"invalid named material input"};
        }
        edges.push_back(input.node);
    }
    return edges;
}

auto Nodes::save_input_names(std::span<NamedInput const> inputs) -> std::uint32_t {
    auto const offset{static_cast<std::uint32_t>(input_names_.size())};
    for (auto const& input : inputs) {
        input_names_.push_back(input.name);
    }
    return offset;
}

auto Nodes::inputs(NodeHandle node) const -> std::span<NodeHandle const> {
    auto const range{input_ranges_[node.value]};
    return std::span{inputs_}.subspan(range.begin, range.count);
}

auto Nodes::constant(NodeHandle node, std::size_t component) const -> double {
    assert(kind(node) == NodeKind::constant && component < 4);
    return constants_.components[component][payloads_[node.value]];
}

auto Nodes::texture_sampler_type(NodeHandle node) const -> lispb::LanguageKeyword {
    auto const payload{payloads_[node.value]};
    switch (kind(node)) {
        case NodeKind::parameter:
            return parameters_.samplers[payload];
        case NodeKind::sample:
            return texture_sampler_type(inputs(node).front());
        case NodeKind::texture_object:
            return textures_.samplers[payload];
        default:
            assert(false);
            std::unreachable();
    }
}

auto Nodes::input_names(NodeHandle node) const -> std::span<lispb::StringId const> {
    assert(kind(node) == NodeKind::custom || kind(node) == NodeKind::shader_call);
    auto const payload{payloads_[node.value]};
    auto const offset{kind(node) == NodeKind::custom ? customs_.input_name_offsets[payload]
                                                     : shader_calls_.input_name_offsets[payload]};
    return std::span{input_names_}.subspan(offset, inputs(node).size());
}

auto Nodes::parameter(NodeHandle node) const -> ParameterId {
    assert(kind(node) == NodeKind::parameter);
    return parameters_.indices[payloads_[node.value]];
}

auto Nodes::coordinate_index(NodeHandle node) const -> unsigned {
    assert(kind(node) == NodeKind::texture_coordinate);
    return payloads_[node.value];
}

auto Nodes::instance_data_index(NodeHandle node) const -> unsigned {
    assert(kind(node) == NodeKind::per_instance_custom_data);
    return payloads_[node.value];
}

auto Nodes::description(NodeHandle node) const -> lispb::StringId {
    assert(kind(node) == NodeKind::custom);
    return customs_.descriptions[payloads_[node.value]];
}

auto Nodes::code(NodeHandle node) const -> lispb::StringId {
    assert(kind(node) == NodeKind::custom);
    return customs_.code[payloads_[node.value]];
}

auto Nodes::texture_path(NodeHandle node) const -> lispb::StringId {
    assert(kind(node) == NodeKind::texture_object);
    return textures_.paths[payloads_[node.value]];
}

auto Nodes::component_mask(NodeHandle node) const -> lispb::StringId {
    assert(kind(node) == NodeKind::component_mask);
    return lispb::StringId{payloads_[node.value]};
}

auto Nodes::source_space(NodeHandle node) const -> lispb::LanguageKeyword {
    assert(kind(node) == NodeKind::transform_position);
    return transforms_.sources[payloads_[node.value]];
}

auto Nodes::destination_space(NodeHandle node) const -> lispb::LanguageKeyword {
    assert(kind(node) == NodeKind::transform_position);
    return transforms_.destinations[payloads_[node.value]];
}

auto Nodes::scene_texture(NodeHandle node) const -> lispb::LanguageKeyword {
    assert(kind(node) == NodeKind::scene_texture);
    return static_cast<LanguageKeyword>(payloads_[node.value]);
}

auto Nodes::shader_path(NodeHandle node) const -> lispb::StringId {
    assert(kind(node) == NodeKind::shader_call);
    return shader_calls_.paths[payloads_[node.value]];
}

auto Nodes::shader_function(NodeHandle node) const -> lispb::StringId {
    assert(kind(node) == NodeKind::shader_call);
    return shader_calls_.functions[payloads_[node.value]];
}

auto Nodes::add_constant(SourceSpan span, std::span<double const> values) -> NodeResult {
    auto const type{numeric_type(values.size())};
    if (!type || !std::ranges::all_of(values, [](double value) { return std::isfinite(value); })) {
        return std::unexpected{"constant requires one to four finite components"};
    }
    auto const payload{static_cast<std::uint32_t>(constants_.components.front().size())};
    for (std::size_t component{}; component < 4; ++component) {
        constants_.components[component].push_back(component < values.size() ? values[component]
                                                                             : 0.0);
    }
    return append(NodeKind::constant, *type, span, {}, payload);
}

auto Nodes::add_parameter(LanguageKeyword type,
                          SourceSpan span,
                          ParameterId index,
                          LanguageKeyword sampler) -> NodeResult {
    if (!lispb::is_material_value_type(type) || !lispb::is_material_sampler(sampler)) {
        return std::unexpected{"invalid parameter type or sampler"};
    }
    auto const payload{static_cast<std::uint32_t>(parameters_.indices.size())};
    parameters_.indices.push_back(index);
    parameters_.samplers.push_back(sampler);
    return append(NodeKind::parameter, type, span, {}, payload);
}

auto Nodes::add_texture_coordinate(SourceSpan span, std::uint64_t index) -> NodeResult {
    if (index > 7) {
        return std::unexpected{"texture-coordinate index must be an integer from 0 to 7"};
    }
    return append(NodeKind::texture_coordinate,
                  LanguageKeyword::float2,
                  span,
                  {},
                  static_cast<std::uint32_t>(index));
}

auto Nodes::add_per_instance_custom_data(SourceSpan span, std::uint64_t index) -> NodeResult {
    if (index > std::numeric_limits<std::int32_t>::max()) {
        return std::unexpected{"per-instance custom-data index must fit a nonnegative int32"};
    }
    return append(NodeKind::per_instance_custom_data,
                  LanguageKeyword::float_,
                  span,
                  {},
                  static_cast<std::uint32_t>(index));
}

auto Nodes::add_texture_object(lispb::Strings const& strings,
                               SourceSpan span,
                               lispb::StringId path,
                               LanguageKeyword sampler) -> NodeResult {
    if (strings.view(path).empty() || !lispb::is_material_sampler(sampler)) {
        return std::unexpected{"invalid texture object path or sampler"};
    }
    auto const payload{static_cast<std::uint32_t>(textures_.paths.size())};
    textures_.paths.push_back(path);
    textures_.samplers.push_back(sampler);
    return append(NodeKind::texture_object, LanguageKeyword::texture, span, {}, payload);
}

auto Nodes::add_component_mask(lispb::Strings const& strings,
                               SourceSpan span,
                               NodeHandle input,
                               lispb::StringId mask) -> NodeResult {
    auto const spelling{strings.view(mask)};
    auto const result_type{numeric_type(spelling.size())};
    if (input.value >= size() || !result_type) {
        return std::unexpected{"invalid component-mask input or width"};
    }

    auto const input_width{component_count(type(input))};
    std::size_t next_component{};
    for (auto const character : spelling) {
        auto const component{std::string_view{"rgba"}.find(character)};
        if (component < next_component || component >= input_width) {
            return std::unexpected{
                "component mask must select ordered, unique components present in the input"};
        }
        next_component = component + 1;
    }
    return append(NodeKind::component_mask, *result_type, span, std::array{input}, mask.value);
}

auto Nodes::add_transform_position(SourceSpan span,
                                   NodeHandle input,
                                   LanguageKeyword source,
                                   LanguageKeyword destination) -> NodeResult {
    if (input.value >= size() || type(input) != LanguageKeyword::float3 ||
        !lispb::is_material_position_space(source) ||
        !lispb::is_material_position_space(destination) || source == destination) {
        return std::unexpected{
            "transform-position requires a float3 input and distinct supported spaces"};
    }
    auto const payload{static_cast<std::uint32_t>(transforms_.sources.size())};
    transforms_.sources.push_back(source);
    transforms_.destinations.push_back(destination);
    return append(
        NodeKind::transform_position, LanguageKeyword::float3, span, std::array{input}, payload);
}

auto Nodes::add_scene_texture(SourceSpan span, LanguageKeyword texture) -> NodeResult {
    if (!lispb::is_material_scene_texture(texture)) {
        return std::unexpected{"invalid scene texture"};
    }
    auto const type{texture == LanguageKeyword::scene_depth ? LanguageKeyword::float_
                                                            : LanguageKeyword::float4};
    return append(NodeKind::scene_texture, type, span, {}, static_cast<std::uint32_t>(texture));
}

auto Nodes::add_custom(lispb::Strings const& strings,
                       LanguageKeyword type,
                       SourceSpan span,
                       std::span<NamedInput const> inputs,
                       lispb::StringId description,
                       lispb::StringId code) -> NodeResult {
    if (!lispb::is_material_numeric_type(type) || strings.view(code).empty()) {
        return std::unexpected{"custom requires a numeric result and nonempty HLSL"};
    }
    auto edges{named_edges(strings, inputs)};
    if (!edges) {
        return std::unexpected{edges.error()};
    }
    auto const payload{static_cast<std::uint32_t>(customs_.code.size())};
    customs_.descriptions.push_back(description);
    customs_.code.push_back(code);
    customs_.input_name_offsets.push_back(save_input_names(inputs));
    return append(NodeKind::custom, type, span, *edges, payload);
}

auto Nodes::add_shader_call(lispb::Strings const& strings,
                            LanguageKeyword type,
                            SourceSpan span,
                            std::span<NamedInput const> inputs,
                            lispb::StringId path,
                            lispb::StringId function) -> NodeResult {
    auto const spelling{strings.view(path)};
    if (!lispb::is_material_numeric_type(type) || !spelling.starts_with('/') ||
        !(spelling.ends_with(".ush") || spelling.ends_with(".usf")) ||
        !lispb::is_identifier_spelling(strings.view(function))) {
        return std::unexpected{"invalid shader-call result type, include path or function name"};
    }
    auto edges{named_edges(strings, inputs)};
    if (!edges) {
        return std::unexpected{edges.error()};
    }
    auto const payload{static_cast<std::uint32_t>(shader_calls_.paths.size())};
    shader_calls_.paths.push_back(path);
    shader_calls_.functions.push_back(function);
    shader_calls_.input_name_offsets.push_back(save_input_names(inputs));
    return append(NodeKind::shader_call, type, span, *edges, payload);
}

}
