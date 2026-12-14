#include <lispb/material_compiler.h>

#include <ioj/format_writer.h>

#include <lispb/compilation.h>
#include <lispb/language_keyword.h>
#include <lispb/material_analysis.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/syntax.h>
#include <material_gen/CompiledMaterial.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/material_type_rules.h>
#include <material_gen/MaterialIR.h>
#include <material_gen/NodeKind.h>
#include <material_gen/SourceHash.h>
#include <material_gen/TextureResolver.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

struct ProjectResolver {
    fs::path project_root;
    mutable std::vector<fs::path> dependencies;
};

auto resolve_texture(void const* const ctx, std::string_view const requested)
    -> std::optional<std::string> {
    auto const& resolver{*static_cast<ProjectResolver const*>(ctx)};
    if (requested.empty() || requested.front() != '/') {
        return std::nullopt;
    }

    auto package_path{std::string{requested}};
    auto const slash{package_path.rfind('/')};
    auto const object_separator{package_path.rfind('.')};
    if (object_separator != std::string::npos && object_separator > slash) {
        package_path.resize(object_separator);
    }

    auto const mount_end{package_path.find('/', 1)};
    if (mount_end == std::string::npos || mount_end + 1 >= package_path.size()) {
        return std::nullopt;
    }
    auto const mount{package_path.substr(1, mount_end - 1)};
    auto const relative_package{package_path.substr(mount_end + 1)};
    if (mount == "Engine") {
        auto const leaf_position{package_path.rfind('/')};
        return std::format("{}.{}", package_path, package_path.substr(leaf_position + 1));
    }
    auto asset_file{mount == "Game"
                        ? resolver.project_root / "Content" / relative_package
                        : resolver.project_root / "Plugins" / mount / "Content" / relative_package};
    asset_file += ".uasset";

    std::error_code error;
    if (!fs::is_regular_file(asset_file, error) || error) {
        return std::nullopt;
    }
    if (std::ranges::find(resolver.dependencies, asset_file) == resolver.dependencies.end()) {
        resolver.dependencies.push_back(asset_file);
    }
    auto const leaf_position{package_path.rfind('/')};
    return std::format("{}.{}", package_path, package_path.substr(leaf_position + 1));
}

auto resolve_shader_include(ProjectResolver& resolver, std::string_view const requested) -> bool {
    fs::path shader_file;
    constexpr std::string_view plugin_prefix{"/Plugin/"};
    constexpr std::string_view project_prefix{"/Project/"};
    if (requested.starts_with(plugin_prefix)) {
        auto const remaining{requested.substr(plugin_prefix.size())};
        auto const separator{remaining.find('/')};
        if (separator != std::string_view::npos) {
            shader_file = resolver.project_root / "Plugins" / remaining.substr(0, separator) /
                          "Shaders" / remaining.substr(separator + 1);
        }
    } else if (requested.starts_with(project_prefix)) {
        shader_file = resolver.project_root / "Shaders" / requested.substr(project_prefix.size());
    }

    std::error_code error;
    if (shader_file.empty() || !fs::is_regular_file(shader_file, error) || error) {
        return false;
    }
    if (std::ranges::find(resolver.dependencies, shader_file) == resolver.dependencies.end()) {
        resolver.dependencies.push_back(std::move(shader_file));
    }
    return true;
}

auto analyze_material(lispb::Syntax& syntax,
                      lispb::SourceFileId source,
                      lispb::FormId const declaration,
                      ProjectResolver& resolver)
    -> std::expected<material_synth::ValidatedMaterial, material_synth::Diagnostic> {
    auto analysis{material_synth::analyze_declaration(
        syntax, source, declaration, {&resolver, resolve_texture})};
    if (!analysis) {
        return analysis;
    }

    auto const& nodes{analysis->get().nodes};
    auto const& strings{syntax.strings()};
    for (auto const node : nodes.handles()) {
        if (nodes.kind(node) != material_synth::NodeKind::shader_call) {
            continue;
        }
        auto const requested{strings.view(nodes.shader_path(node))};
        if (!resolve_shader_include(resolver, requested)) {
            auto const span{nodes.span(node)};
            return std::unexpected{material_synth::Diagnostic{
                std::string{strings.view(span.path)},
                span.line,
                span.column,
                std::format("unresolved shader include '{}'", requested)}};
        }
    }
    return analysis;
}

} // namespace

auto lispb::dump_material_ir(material_synth::ValidatedMaterial const& validated,
                             Strings const& strings) -> std::string {
    std::string result;
    ioj::FormatWriter write{std::back_inserter(result)};
    auto const& material{validated.get()};
    auto const& settings{material.settings};
    auto const& parameters{material.parameters};
    auto const& nodes{material.nodes};
    auto const& outputs{material.outputs};
    auto quoted = [&result](std::string_view const text) {
        result += '"';
        for (auto const character : text) {
            if (character == '"' || character == '\\') {
                result += '\\';
            }
            result += character;
        }
        result += '"';
    };

    write("material {}\nasset {}\ndomain {}\nblend {}\nshading {}\n"
          "two-sided {:d}\ndisable-depth-test {:d}\nused-with-instanced-static-meshes {:d}\n"
          "used-with-particle-sprites {:d}\nadopt-existing {:d}\nopacity-mask-clip {:.6g}\n",
          strings.view(settings.name),
          strings.view(settings.package_path),
          to_serialized_string(settings.domain),
          to_serialized_string(settings.blend_mode),
          to_serialized_string(settings.shading_model),
          settings.flags.two_sided(),
          settings.flags.disable_depth_test(),
          settings.flags.used_with_instanced_static_meshes(),
          settings.flags.used_with_particle_sprites(),
          settings.flags.adopt_existing(),
          settings.opacity_mask_clip_value);

    write("parameters {}\n", parameters.size());
    for (auto const parameter : parameters.handles()) {
        auto const index{parameter.value};
        auto const type{parameters.type[index]};
        write("  [{}] {} {} node={}",
              index,
              strings.view(parameters.name[index]),
              to_serialized_string(type),
              parameters.node[index].value);
        if (type == lispb::LanguageKeyword::texture) {
            write(" default={} sampler={}",
                  strings.view(parameters.texture_path[index]),
                  to_serialized_string(parameters.texture_sampler_type[index]));
        } else {
            result += " default=[";
            auto const components{material_synth::component_count(type)};
            for (std::size_t component{}; component < components; ++component) {
                write("{}{:.6g}",
                      component == 0 ? "" : ",",
                      parameters.default_values[component][index]);
            }
            result += ']';
        }
        result += '\n';
    }

    write("nodes {}\n", nodes.size());
    for (auto const node : nodes.handles()) {
        auto const index{node.value};
        auto const kind{nodes.kind(node)};
        auto const type{nodes.type(node)};
        auto const inputs{nodes.inputs(node)};
        auto const input_count{inputs.size()};
        write(
            "  [{}] {} {} inputs=", index, to_serialized_string(kind), to_serialized_string(type));
        for (std::size_t input{}; input < input_count; ++input) {
            write("{}{}", input == 0 ? "[" : ",", inputs[input].value);
        }
        result += inputs.empty() ? "[]" : "]";
        if (kind == material_synth::NodeKind::constant) {
            result += " value=[";
            auto const component_count{material_synth::component_count(type)};
            for (std::size_t component{}; component < component_count; ++component) {
                write("{}{:.6g}", component == 0 ? "" : ",", nodes.constant(node, component));
            }
            result += ']';
        } else if (kind == material_synth::NodeKind::parameter) {
            write(" parameter={}", nodes.parameter(node).value);
        } else if (kind == material_synth::NodeKind::texture_coordinate) {
            write(" coordinate={}", nodes.coordinate_index(node));
        } else if (kind == material_synth::NodeKind::per_instance_custom_data) {
            write(" data-index={}", nodes.instance_data_index(node));
        } else if (kind == material_synth::NodeKind::custom) {
            result += " description=";
            quoted(strings.view(nodes.description(node)));
            result += " code=";
            quoted(strings.view(nodes.code(node)));
        } else if (kind == material_synth::NodeKind::texture_object) {
            result += " texture=";
            quoted(strings.view(nodes.texture_path(node)));
        } else if (kind == material_synth::NodeKind::component_mask) {
            write(" mask={}", strings.view(nodes.component_mask(node)));
        } else if (kind == material_synth::NodeKind::shader_call) {
            result += " include=";
            quoted(strings.view(nodes.shader_path(node)));
            write(" function={}", strings.view(nodes.shader_function(node)));
        }
        auto const span{nodes.span(node)};
        write(" @ {}:{}:{}\n", strings.view(span.path), span.line, span.column);
        if (kind == material_synth::NodeKind::custom ||
            kind == material_synth::NodeKind::shader_call) {
            auto const names{nodes.input_names(node)};
            for (std::size_t input{}; input < input_count; ++input) {
                auto const edge{inputs[input]};
                write("    custom-input {} {} node={}\n",
                      strings.view(names[input]),
                      to_serialized_string(nodes.type(edge)),
                      edge.value);
            }
        }
    }

    for (auto const output : outputs.handles()) {
        write("output {} node={}\n",
              to_serialized_string(outputs.kind[output.value]),
              outputs.node[output.value].value);
    }
    for (auto const& dependency : material.texture_dependencies) {
        write("texture {}\n", strings.view(dependency));
    }
    return result;
}

auto lispb::analyze_material_declaration(lispb::Syntax& syntax,
                                         lispb::SourceFileId const source,
                                         lispb::FormId const declaration,
                                         Compilation& result,
                                         fs::path const& input_path,
                                         fs::path const& project_root_path)
    -> material_synth::ValidatedMaterial {
    auto const input{fs::absolute(input_path).lexically_normal()};
    auto const project_root{fs::absolute(project_root_path).lexically_normal()};
    ProjectResolver resolver{.project_root = project_root};
    auto analysis{analyze_material(syntax, source, declaration, resolver)};
    if (!analysis) {
        auto const& diagnostic{analysis.error()};
        throw std::runtime_error{std::format("{}:{}:{}: error: {}\n",
                                             diagnostic.path,
                                             diagnostic.line,
                                             diagnostic.column,
                                             diagnostic.message)};
    }

    result.dependencies.push_back(input);
    result.dependencies.insert(
        result.dependencies.end(), resolver.dependencies.begin(), resolver.dependencies.end());
    return std::move(*analysis);
}

void lispb::generate_material(material_synth::ValidatedMaterial const& material,
                              Strings const& strings,
                              Compilation& result,
                              std::string_view source_text,
                              std::string const& source_path,
                              fs::path output,
                              MaterialHashSource hash_source) {
    auto const source_bytes{
        std::span{reinterpret_cast<std::uint8_t const*>(source_text.data()), source_text.size()}};
    auto hash{material_synth::sha256(source_bytes)};
    if (hash_source == MaterialHashSource::imported_graph) {
        auto graph{material_synth::serialize(material, strings, source_path, hash)};
        if (!graph) {
            throw std::runtime_error{graph.error()};
        }
        hash = material_synth::sha256(*graph);
    }
    auto artifact{material_synth::serialize(material, strings, source_path, hash)};
    if (!artifact) {
        throw std::runtime_error{
            std::format("Unable to serialize compiled material: {}", artifact.error())};
    }
    result.add_binary(std::move(output), std::move(*artifact));
}
