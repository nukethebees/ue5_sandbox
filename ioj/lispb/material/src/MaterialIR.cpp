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

namespace {

auto report(lispb::Strings const& strings, SourceSpan const& span, std::string message)
    -> std::unexpected<Diagnostic> {
    return std::unexpected{Diagnostic{
        std::string{strings.view(span.path)}, span.line, span.column, std::move(message)}};
}

auto valid_asset_path(MaterialSettings const& settings, lispb::Strings const& strings) -> bool {
    auto const path{strings.view(settings.package_path)};
    auto const generated{path.find("/Generated/Materials/")};
    auto const leaf_position{path.rfind('/')};
    auto const structurally_valid{!path.empty() && path.front() == '/' &&
                                  path.find('/', 1) != std::string::npos &&
                                  leaf_position != std::string::npos &&
                                  path.substr(leaf_position + 1) == strings.view(settings.name) &&
                                  path.find('.', leaf_position) == std::string::npos};
    auto const generated_path{generated != std::string::npos && generated != 0 &&
                              path.find('/', 1) == generated};
    return structurally_valid && (generated_path || settings.flags.adopt_existing());
}

}

auto ValidatedMaterial::try_make(MaterialIR material, lispb::Strings const& strings)
    -> std::expected<ValidatedMaterial, Diagnostic> {
    auto const& settings{material.settings};
    auto const flags{settings.flags};
    auto const uses_surface_flags{flags.two_sided() || flags.disable_depth_test() ||
                                  flags.used_with_instanced_static_meshes() ||
                                  flags.used_with_particle_sprites()};

    if (!lispb::is_identifier_spelling(strings.view(settings.name)) ||
        !valid_asset_path(settings, strings) || !lispb::is_material_domain(settings.domain) ||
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
        auto const name{strings.view(parameters.name[index])};
        auto const span{parameters.span[index]};
        if (!lispb::is_identifier_spelling(name)) {
            return report(strings, span, "invalid parameter name");
        }
        if (!names.insert(name).second) {
            return report(strings, span, std::format("duplicate parameter name '{}'", name));
        }

        auto const type{parameters.type[index]};
        auto const node{parameters.node[index]};
        auto const sampler{parameters.texture_sampler_type[index]};
        if (node.value >= nodes.size() || nodes.kind(node) != NodeKind::parameter ||
            nodes.parameter(node) != parameter || nodes.type(node) != type ||
            nodes.texture_sampler_type(node) != sampler ||
            (type == lispb::LanguageKeyword::texture &&
             strings.view(parameters.texture_path[index]).empty()) ||
            !std::ranges::all_of(
                std::views::iota(std::size_t{}, component_count(type)), [&](std::size_t component) {
                    return std::isfinite(parameters.default_values[component][index]);
                })) {
            return report(strings, span, std::format("malformed parameter node for '{}'", name));
        }
    }

    for (auto const node : nodes.handles()) {
        auto const kind{nodes.kind(node)};
        if (kind == NodeKind::parameter) {
            auto const parameter{nodes.parameter(node)};
            if (parameter.value >= parameters.size() ||
                parameters.type[parameter.value] != nodes.type(node)) {
                return report(strings, nodes.span(node), "malformed parameter node");
            }
        } else if (kind == NodeKind::per_instance_custom_data &&
                   settings.domain != lispb::LanguageKeyword::surface) {
            return report(
                strings, nodes.span(node), "per-instance custom data requires a surface material");
        } else if (kind == NodeKind::scene_texture &&
                   settings.domain != lispb::LanguageKeyword::post_process) {
            return report(
                strings, nodes.span(node), "scene texture requires a post-process material");
        }
    }

    std::set<std::string_view> dependencies;
    for (auto const dependency : material.texture_dependencies) {
        auto const path{strings.view(dependency)};
        if (path.empty() || !dependencies.insert(path).second) {
            return std::unexpected{Diagnostic{{}, 1, 1, "invalid or duplicate texture dependency"}};
        }
    }

    auto const& outputs{material.outputs};
    std::set<lispb::LanguageKeyword> output_names;
    for (auto const output : outputs.handles()) {
        auto const kind{outputs.kind[output.value]};
        auto const node{outputs.node[output.value]};
        auto const span{outputs.span[output.value]};
        if (!lispb::is_material_output(kind)) {
            return report(strings, span, "invalid material output kind");
        }
        if (node.value >= nodes.size()) {
            return report(
                strings,
                span,
                std::format("invalid node handle for output '{}'", to_serialized_string(kind)));
        }

        auto const type{nodes.type(node)};
        if (kind == lispb::LanguageKeyword::emissive) {
            if (type != lispb::LanguageKeyword::float3 && type != lispb::LanguageKeyword::float4) {
                return report(strings, span, "emissive output requires float3 or float4");
            }
        } else if (kind == lispb::LanguageKeyword::opacity &&
                   settings.domain == lispb::LanguageKeyword::surface &&
                   (settings.blend_mode == lispb::LanguageKeyword::translucent ||
                    settings.blend_mode == lispb::LanguageKeyword::additive ||
                    settings.blend_mode == lispb::LanguageKeyword::alpha_composite)) {
            if (type != lispb::LanguageKeyword::float_) {
                return report(strings, span, "opacity output requires float");
            }
        } else if (kind == lispb::LanguageKeyword::base_color &&
                   settings.domain == lispb::LanguageKeyword::surface) {
            if (type != lispb::LanguageKeyword::float3 && type != lispb::LanguageKeyword::float4) {
                return report(strings, span, "base-color output requires float3 or float4");
            }
        } else if (kind == lispb::LanguageKeyword::opacity_mask &&
                   settings.domain == lispb::LanguageKeyword::surface &&
                   settings.blend_mode == lispb::LanguageKeyword::masked) {
            if (type != lispb::LanguageKeyword::float_) {
                return report(strings, span, "opacity-mask output requires float");
            }
        } else if (kind == lispb::LanguageKeyword::world_position_offset &&
                   settings.domain == lispb::LanguageKeyword::surface) {
            if (type != lispb::LanguageKeyword::float3) {
                return report(strings, span, "world-position-offset output requires float3");
            }
        } else {
            return report(strings, span, "output is not supported by the material domain");
        }

        if (!output_names.insert(kind).second) {
            return report(strings, span, "duplicate material output");
        }
    }

    if (!output_names.contains(lispb::LanguageKeyword::emissive) ||
        ((settings.domain == lispb::LanguageKeyword::ui ||
          settings.domain == lispb::LanguageKeyword::post_process) &&
         outputs.size() != 1)) {
        return std::unexpected{
            Diagnostic{{}, 1, 1, "material outputs do not match the material domain"}};
    }

    return ValidatedMaterial{std::move(material)};
}

}
