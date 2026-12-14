#include <material_gen/MaterialIR.h>

#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/Indices.h>
#include <material_gen/material_type_rules.h>
#include <material_gen/NodeKind.h>
#include <material_gen/Nodes.h>
#include <material_gen/SourceSpan.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <expected>
#include <format>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace material_synth {

auto MaterialIR::text(lispb::StringId id) const -> std::string_view {
    return strings->view(id);
}

auto MaterialIR::intern(std::string_view value) -> lispb::StringId {
    return strings->intern(value);
}

namespace {

auto report(MaterialIR const& material, SourceSpan const& span, std::string message)
    -> std::unexpected<Diagnostic> {
    return std::unexpected{Diagnostic{
        std::string{material.text(span.path)}, span.line, span.column, std::move(message)}};
}

auto valid_handle(MaterialIR const& material, NodeHandle const handle) -> bool {
    return handle.value < material.nodes.size();
}

auto validate_typed_inputs(MaterialIR const& material, NodeHandle node)
    -> std::expected<void, Diagnostic> {
    auto const& nodes{material.nodes};
    auto const inputs{nodes.inputs(node)};
    auto const declarations{nodes.custom_inputs(node)};
    auto const input_count{declarations.size()};
    std::set<std::string_view> names;
    for (std::size_t index{}; index < input_count; ++index) {
        auto const declaration{declarations[index]};
        auto const name{material.text(nodes.input_declarations.name[declaration.value])};
        auto const type{nodes.input_declarations.type[declaration.value]};
        if (!lispb::is_identifier_spelling(name) || !names.insert(name).second ||
            !lispb::is_material_value_type(type) || nodes.type(inputs[index]) != type) {
            auto const label{nodes.kind(node) == NodeKind::custom ? "custom" : "shader-call"};
            return report(
                material, nodes.span(node), std::format("malformed {} input '{}'", label, name));
        }
    }

    return {};
}

auto valid_asset_path(MaterialIR const& material) -> bool {
    auto const& settings{material.settings};
    auto const path{material.text(settings.package_path)};
    auto const generated{path.find("/Generated/Materials/")};
    auto const leaf_position{path.rfind('/')};
    auto const structurally_valid{!path.empty() && path.front() == '/' &&
                                  path.find('/', 1) != std::string::npos &&
                                  leaf_position != std::string::npos &&
                                  path.substr(leaf_position + 1) == material.text(settings.name) &&
                                  path.find('.', leaf_position) == std::string::npos};
    auto const generated_path{generated != std::string::npos && generated != 0 &&
                              path.find('/', 1) == generated};
    return structurally_valid && (generated_path || settings.flags.adopt_existing());
}

}

auto validate(MaterialIR const& material) -> std::expected<void, Diagnostic> {
    auto const& settings{material.settings};
    auto const flags{settings.flags};
    auto const uses_surface_flags{flags.two_sided() || flags.disable_depth_test() ||
                                  flags.used_with_instanced_static_meshes() ||
                                  flags.used_with_particle_sprites()};

    if (!lispb::is_identifier_spelling(material.text(settings.name)) ||
        !valid_asset_path(material) || !lispb::is_material_domain(settings.domain) ||
        !lispb::is_material_blend(settings.blend_mode) ||
        !lispb::is_material_shading(settings.shading_model) ||
        !std::isfinite(settings.opacity_mask_clip_value) ||
        settings.opacity_mask_clip_value < 0.0 || settings.opacity_mask_clip_value > 1.0 ||
        (settings.domain == lispb::LanguageKeyword::ui &&
         (settings.blend_mode != lispb::LanguageKeyword::additive ||
          settings.shading_model != lispb::LanguageKeyword::default_lit || uses_surface_flags)) ||
        (settings.domain == lispb::LanguageKeyword::post_process &&
         (settings.blend_mode != lispb::LanguageKeyword::opaque ||
          settings.shading_model != lispb::LanguageKeyword::unlit || uses_surface_flags)) ||
        (flags.disable_depth_test() && settings.blend_mode != lispb::LanguageKeyword::translucent &&
         settings.blend_mode != lispb::LanguageKeyword::alpha_composite)) {
        return std::unexpected{Diagnostic{{}, 1, 1, "invalid or unsafe material settings"}};
    }

    auto const& parameters{material.parameters};
    auto const& nodes{material.nodes};
    std::set<std::string_view> names;
    for (auto const parameter : parameters.handles()) {
        auto const index{parameter.value};
        auto const name{material.text(parameters.name[index])};
        auto const span{parameters.span[index]};
        if (!lispb::is_identifier_spelling(name)) {
            return report(material, span, "invalid parameter name");
        }
        if (!names.insert(name).second) {
            return report(material, span, std::format("duplicate parameter name '{}'", name));
        }

        auto const type{parameters.type[index]};
        auto const node{parameters.node[index]};
        auto const sampler{parameters.texture_sampler_type[index]};
        if (!lispb::is_material_value_type(type) ||
            (type == lispb::LanguageKeyword::texture &&
             material.text(parameters.texture_path[index]).empty()) ||
            (lispb::is_material_numeric_type(type) &&
             !std::ranges::all_of(std::views::iota(std::size_t{}, component_count(type)),
                                  [&](std::size_t component) {
                                      return std::isfinite(
                                          parameters.default_values[component][index]);
                                  })) ||
            !valid_handle(material, node) || nodes.kind(node) != NodeKind::parameter ||
            nodes.parameter(node) != parameter || nodes.type(node) != type ||
            !lispb::is_material_sampler(sampler) || nodes.texture_sampler_type(node) != sampler) {
            return report(material, span, std::format("malformed parameter node for '{}'", name));
        }
    }

    auto const& outputs{material.outputs};
    for (auto const output : outputs.handles()) {
        auto const kind{outputs.kind[output.value]};
        auto const span{outputs.span[output.value]};
        if (!lispb::is_material_output(kind)) {
            return report(material, span, "invalid material output kind");
        }
        if (!valid_handle(material, outputs.node[output.value])) {
            return report(
                material,
                span,
                std::format("invalid node handle for output '{}'", to_serialized_string(kind)));
        }
    }

    for (auto const node : nodes.handles()) {
        auto const kind{nodes.kind(node)};
        auto const type{nodes.type(node)};
        auto const span{nodes.span(node)};
        if (kind < NodeKind::constant || kind > NodeKind::vertex_color ||
            !lispb::is_material_value_type(type)) {
            return report(material, span, "invalid material node kind or type");
        }

        auto const inputs{nodes.inputs(node)};
        for (auto const input : inputs) {
            if (input.value >= node.value) {
                return report(material, span, "node input must reference an earlier valid node");
            }
        }

        switch (kind) {
            case NodeKind::constant:
                if (!lispb::is_material_numeric_type(type) ||
                    nodes.component_count(node) != component_count(type) || !inputs.empty() ||
                    !std::ranges::all_of(std::views::iota(std::size_t{}, component_count(type)),
                                         [&](std::size_t component) {
                                             return std::isfinite(nodes.constant(node, component));
                                         })) {
                    return report(material, span, "malformed constant node");
                }
                break;
            case NodeKind::parameter: {
                auto const parameter{nodes.parameter(node)};
                if (parameter.value >= parameters.size() || !inputs.empty() ||
                    parameters.type[parameter.value] != type) {
                    return report(material, span, "malformed parameter node");
                }
                break;
            }
            case NodeKind::texture_coordinate:
                if (type != lispb::LanguageKeyword::float2 || nodes.coordinate_index(node) > 7 ||
                    !inputs.empty()) {
                    return report(material, span, "malformed texture-coordinate node");
                }
                break;
            case NodeKind::per_instance_custom_data:
                if (settings.domain != lispb::LanguageKeyword::surface ||
                    type != lispb::LanguageKeyword::float_ || !inputs.empty()) {
                    return report(material, span, "malformed per-instance custom-data node");
                }
                break;
            case NodeKind::add:
            case NodeKind::multiply: {
                if (inputs.size() < 2) {
                    return report(material, span, "malformed n-ary arithmetic node");
                }

                auto result_type{nodes.type(inputs.front())};
                for (auto const input : inputs.subspan(1)) {
                    auto const promoted{promote_value_types(result_type, nodes.type(input))};
                    if (!promoted) {
                        return report(material, span, "malformed n-ary arithmetic node");
                    }
                    result_type = *promoted;
                }

                if (result_type != type) {
                    return report(material, span, "malformed n-ary arithmetic node");
                }
                break;
            }
            case NodeKind::subtract:
            case NodeKind::divide:
                if (inputs.size() != 2 ||
                    promote_value_types(nodes.type(inputs[0]), nodes.type(inputs[1])) != type) {
                    return report(material, span, "malformed arithmetic node");
                }
                break;
            case NodeKind::lerp:
                if (inputs.size() != 3 ||
                    promote_value_types(nodes.type(inputs[0]), nodes.type(inputs[1])) != type ||
                    (nodes.type(inputs[2]) != lispb::LanguageKeyword::float_ &&
                     nodes.type(inputs[2]) != type)) {
                    return report(material, span, "malformed lerp node");
                }
                break;
            case NodeKind::saturate:
                if (inputs.size() != 1 || nodes.type(inputs[0]) != type ||
                    !lispb::is_material_numeric_type(type)) {
                    return report(material, span, "malformed saturate node");
                }
                break;
            case NodeKind::step:
                if (type != lispb::LanguageKeyword::float_ || inputs.size() != 2 ||
                    nodes.type(inputs[0]) != lispb::LanguageKeyword::float_ ||
                    nodes.type(inputs[1]) != lispb::LanguageKeyword::float_) {
                    return report(material, span, "malformed step node");
                }
                break;
            case NodeKind::sample:
                if (inputs.size() != 2 ||
                    nodes.type(inputs[0]) != lispb::LanguageKeyword::texture ||
                    nodes.type(inputs[1]) != lispb::LanguageKeyword::float2 ||
                    type != lispb::LanguageKeyword::float4 ||
                    nodes.texture_sampler_type(node) != nodes.texture_sampler_type(inputs[0])) {
                    return report(material, span, "malformed texture sample node");
                }
                break;
            case NodeKind::custom:
                if (!lispb::is_material_numeric_type(type) ||
                    material.text(nodes.code(node)).empty() ||
                    nodes.custom_inputs(node).size() != inputs.size()) {
                    return report(material, span, "malformed custom node");
                }
                if (auto result{validate_typed_inputs(material, node)}; !result) {
                    return result;
                }
                break;
            case NodeKind::vector_constructor:
                if (type == lispb::LanguageKeyword::float_ ||
                    !lispb::is_material_numeric_type(type) ||
                    inputs.size() != component_count(type) ||
                    std::ranges::any_of(inputs, [&](NodeHandle const input) {
                        return nodes.type(input) != lispb::LanguageKeyword::float_;
                    })) {
                    return report(material, span, "malformed vector-constructor node");
                }
                break;
            case NodeKind::time:
                if (type != lispb::LanguageKeyword::float_ || !inputs.empty()) {
                    return report(material, span, "malformed time node");
                }
                break;
            case NodeKind::sine:
            case NodeKind::cosine:
                if (type != lispb::LanguageKeyword::float_ || inputs.size() != 1 ||
                    nodes.type(inputs.front()) != lispb::LanguageKeyword::float_) {
                    return report(material, span, "malformed trigonometric node");
                }
                break;
            case NodeKind::texture_object:
                if (type != lispb::LanguageKeyword::texture ||
                    material.text(nodes.texture_path(node)).empty() || !inputs.empty()) {
                    return report(material, span, "malformed texture-object node");
                }
                break;
            case NodeKind::component_mask: {
                auto const mask{material.text(nodes.component_mask(node))};
                if (inputs.size() != 1 || mask.empty() || mask.size() != component_count(type)) {
                    return report(material, span, "malformed component-mask node");
                }

                auto const input_components{component_count(nodes.type(inputs.front()))};
                std::size_t previous_component{};
                auto const count{mask.size()};
                for (std::size_t index{}; index < count; ++index) {
                    auto const component{std::string_view{"rgba"}.find(mask[index])};
                    if (component >= input_components ||
                        (index != 0 && component <= previous_component)) {
                        return report(material, span, "malformed component-mask node");
                    }
                    previous_component = component;
                }
                break;
            }
            case NodeKind::world_position:
            case NodeKind::object_position:
            case NodeKind::pixel_normal:
            case NodeKind::vertex_normal:
            case NodeKind::camera_vector:
            case NodeKind::camera_position:
                if (type != lispb::LanguageKeyword::float3 || !inputs.empty()) {
                    return report(material, span, "malformed standard material-value node");
                }
                break;
            case NodeKind::vertex_color:
                if (type != lispb::LanguageKeyword::float4 || !inputs.empty()) {
                    return report(material, span, "malformed vertex-color material-value node");
                }
                break;
            case NodeKind::transform_position:
                if (type != lispb::LanguageKeyword::float3 || inputs.size() != 1 ||
                    nodes.type(inputs.front()) != lispb::LanguageKeyword::float3 ||
                    !lispb::is_material_position_space(nodes.source_space(node)) ||
                    !lispb::is_material_position_space(nodes.destination_space(node)) ||
                    nodes.source_space(node) == nodes.destination_space(node)) {
                    return report(material, span, "malformed position-transform node");
                }
                break;
            case NodeKind::scene_texture: {
                auto const texture{nodes.scene_texture(node)};
                auto const expected_type{texture == lispb::LanguageKeyword::scene_depth
                                             ? lispb::LanguageKeyword::float_
                                             : lispb::LanguageKeyword::float4};
                if (settings.domain != lispb::LanguageKeyword::post_process ||
                    !lispb::is_material_scene_texture(texture) || type != expected_type ||
                    !inputs.empty()) {
                    return report(material, span, "malformed scene-texture node");
                }
                break;
            }
            case NodeKind::shader_call: {
                auto const path{material.text(nodes.shader_path(node))};
                if (!lispb::is_material_numeric_type(type) || !path.starts_with('/') ||
                    (!path.ends_with(".ush") && !path.ends_with(".usf")) ||
                    !lispb::is_identifier_spelling(material.text(nodes.shader_function(node))) ||
                    nodes.custom_inputs(node).size() != inputs.size()) {
                    return report(material, span, "malformed shader-call node");
                }
                if (auto result{validate_typed_inputs(material, node)}; !result) {
                    return result;
                }
                break;
            }
        }
    }

    std::set<std::string_view> dependencies;
    for (auto const dependency : material.texture_dependencies) {
        auto const path{material.text(dependency)};
        if (path.empty() || !dependencies.insert(path).second) {
            return std::unexpected{Diagnostic{{}, 1, 1, "invalid or duplicate texture dependency"}};
        }
    }

    std::set<lispb::LanguageKeyword> output_names;
    for (auto const output : outputs.handles()) {
        auto const kind{outputs.kind[output.value]};
        auto const type{nodes.type(outputs.node[output.value])};
        auto const span{outputs.span[output.value]};
        if (kind == lispb::LanguageKeyword::emissive) {
            if (type != lispb::LanguageKeyword::float3 && type != lispb::LanguageKeyword::float4) {
                return report(material, span, "emissive output requires float3 or float4");
            }
        } else if (kind == lispb::LanguageKeyword::opacity &&
                   settings.domain == lispb::LanguageKeyword::surface &&
                   (settings.blend_mode == lispb::LanguageKeyword::translucent ||
                    settings.blend_mode == lispb::LanguageKeyword::additive ||
                    settings.blend_mode == lispb::LanguageKeyword::alpha_composite)) {
            if (type != lispb::LanguageKeyword::float_) {
                return report(material, span, "opacity output requires float");
            }
        } else if (kind == lispb::LanguageKeyword::base_color &&
                   settings.domain == lispb::LanguageKeyword::surface) {
            if (type != lispb::LanguageKeyword::float3 && type != lispb::LanguageKeyword::float4) {
                return report(material, span, "base-color output requires float3 or float4");
            }
        } else if (kind == lispb::LanguageKeyword::opacity_mask &&
                   settings.domain == lispb::LanguageKeyword::surface &&
                   settings.blend_mode == lispb::LanguageKeyword::masked) {
            if (type != lispb::LanguageKeyword::float_) {
                return report(material, span, "opacity-mask output requires float");
            }
        } else if (kind == lispb::LanguageKeyword::world_position_offset &&
                   settings.domain == lispb::LanguageKeyword::surface) {
            if (type != lispb::LanguageKeyword::float3) {
                return report(material, span, "world-position-offset output requires float3");
            }
        } else {
            return report(material, span, "output is not supported by the material domain");
        }

        if (!output_names.insert(kind).second) {
            return report(material, span, "duplicate material output");
        }
    }

    if (!output_names.contains(lispb::LanguageKeyword::emissive) ||
        ((settings.domain == lispb::LanguageKeyword::ui ||
          settings.domain == lispb::LanguageKeyword::post_process) &&
         outputs.size() != 1)) {
        return std::unexpected{
            Diagnostic{{}, 1, 1, "material outputs do not match the material domain"}};
    }

    return {};
}

}
