#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/language_keyword.h>
#include <lispb/material_analysis.h>
#include <lispb/project.h>
#include <lispb/project_loader.h>
#include <lispb/strings.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <material_gen/CompiledMaterial.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/Indices.h>
#include <material_gen/MaterialIR.h>
#include <material_gen/NodeKind.h>
#include <material_gen/Nodes.h>
#include <material_gen/Parameters.h>
#include <material_gen/SourceHash.h>
#include <material_gen/TextureResolver.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>

namespace material_synth {
namespace {

TEST(MaterialGen, ComputesSha256) {
    constexpr std::string_view input{"abc"};
    auto const bytes{std::span{reinterpret_cast<std::uint8_t const*>(input.data()), input.size()}};
    EXPECT_EQ(sha256(bytes), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

auto resolve(void const*, std::string_view const path) -> std::optional<std::string> {
    auto const slash{path.rfind('/')};
    if (path.starts_with("/Missing/") || slash == std::string_view::npos) {
        return std::nullopt;
    }
    return std::string{path} + "." + std::string{path.substr(slash + 1)};
}

struct AnalyzedMaterial {
    AnalyzedMaterial(std::string_view path, std::string_view source)
        : result{analyze(strings, path, source)} {}

    lispb::Strings strings;
    std::expected<ValidatedMaterial, Diagnostic> result;

  private:
    static auto analyze(lispb::Strings& strings, std::string_view path, std::string_view source)
        -> std::expected<ValidatedMaterial, Diagnostic> {
        lispb::Diagnostics parser_diagnostics{strings};
        lispb::Sources sources{strings, parser_diagnostics};
        lispb::Syntax syntax{strings, sources};
        auto const file{sources.add(path, source)};
        auto const forms{syntax.forms(lispb::expand_source(syntax, file))};
        if (forms.size() != 1) {
            return std::unexpected{
                Diagnostic{std::string{path}, 1, 1, "expected one expanded material declaration"}};
        }
        return analyze_declaration(syntax, file, forms.front(), {nullptr, resolve});
    }
};

auto read(std::filesystem::path const& path) -> std::string {
    std::ifstream stream{path};
    return std::string{std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
}

auto node_count(MaterialIR const& material, NodeKind const kind) -> std::ptrdiff_t {
    return std::ranges::count_if(material.nodes.handles(), [&](NodeHandle const node) {
        return material.nodes.kind(node) == kind;
    });
}

TEST(MaterialFrontend, LowersUiGlowGoldenSourceWithStableHandles) {
    std::filesystem::path const source_path{
        "Plugins/SandboxUI/Source/SandboxUI/Private/materials/UiGlowComposite.lispb"};
    AnalyzedMaterial const analysis{source_path.generic_string(), read(source_path)};
    ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
    auto const& material{analysis.result->get()};
    auto const node_handles{material.nodes.handles()};
    EXPECT_EQ(analysis.strings.view(material.settings.name), "M_UiGlowComposite");
    EXPECT_EQ(analysis.strings.view(material.settings.package_path),
              "/SandboxUI/Generated/Materials/M_UiGlowComposite");
    ASSERT_EQ(material.parameters.size(), 4);
    for (std::size_t index{}; index < material.parameters.size(); ++index) {
        EXPECT_EQ(material.parameters.node[index].value, index);
    }
    EXPECT_EQ(material.nodes.kind(NodeHandle{4}), NodeKind::texture_coordinate);
    EXPECT_EQ(node_count(material, NodeKind::sample), 2);
    auto const custom{std::ranges::find_if(node_handles, [&](NodeHandle node) {
        return material.nodes.kind(node) == NodeKind::custom;
    })};
    ASSERT_NE(custom, node_handles.end());
    EXPECT_EQ(material.nodes.type(*custom), lispb::LanguageKeyword::float_);
    auto const names{material.nodes.input_names(*custom)};
    ASSERT_EQ(names.size(), 2);
    EXPECT_EQ(analysis.strings.view(names[1]), "CoreAlpha");
    EXPECT_EQ(material.nodes.kind(material.outputs.node.front()), NodeKind::multiply);
    EXPECT_EQ(material.texture_dependencies.size(), 1);
}

TEST(MaterialFrontend, LowersVertexColourForProceduralRendererMaterials) {
    AnalyzedMaterial const analysis{
        "vertex-colour.scm",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain surface) "
        "(blend additive) (shading unlit) "
        "(usage particle-sprites) "
        "(emissive `(swizzle (vertex-color) rgb)))"};
    ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
    auto const& material{analysis.result->get()};
    auto const node_handles{material.nodes.handles()};
    auto const vertex_colour{std::ranges::find_if(node_handles, [&](NodeHandle node) {
        return material.nodes.kind(node) == NodeKind::vertex_color;
    })};
    ASSERT_NE(vertex_colour, node_handles.end());
    EXPECT_EQ(material.nodes.type(*vertex_colour), lispb::LanguageKeyword::float4);
    EXPECT_TRUE(material.settings.flags.used_with_particle_sprites());
}

TEST(CompiledMaterial, RoundTripsDeterministically) {
    std::filesystem::path const source_path{
        "Plugins/SandboxUI/Source/SandboxUI/Private/materials/UiGlowComposite.lispb"};
    auto const source{read(source_path)};
    AnalyzedMaterial const analysis{source_path.generic_string(), source};
    ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
    auto const source_bytes{
        std::span{reinterpret_cast<std::uint8_t const*>(source.data()), source.size()}};
    auto const relative_path{source_path.generic_string()};
    auto const source_hash{sha256(source_bytes)};
    auto const first{serialize(*analysis.result, analysis.strings, relative_path, source_hash)};
    auto const second{serialize(*analysis.result, analysis.strings, relative_path, source_hash)};
    ASSERT_TRUE(first.has_value()) << first.error();
    ASSERT_TRUE(second.has_value()) << second.error();
    EXPECT_EQ(*first, *second);

    auto const decoded{deserialize(*first)};
    ASSERT_TRUE(decoded.has_value()) << decoded.error();
    auto const& material{decoded->material().get()};
    EXPECT_EQ(decoded->strings().view(decoded->source_path()), relative_path);
    EXPECT_EQ(decoded->strings().view(decoded->source_hash()), source_hash);
    EXPECT_EQ(decoded->strings().view(material.settings.name), "M_UiGlowComposite");
    EXPECT_EQ(material.parameters.size(), 4);
    EXPECT_GT(node_count(material, NodeKind::component_mask), 0);
}

TEST(CompiledMaterial, RejectsWrongVersionCorruptionAndTrailingData) {
    using lispb::LanguageKeyword;
    AnalyzedMaterial const analysis{"x", R"(
(material M (asset "/Game/Generated/Materials/M") (domain surface) (blend additive)
  (let instance '(per-instance-custom-data 2147483647))
  (emissive '(custom float3 ((X float3 (swizzle (sample (texture "/Game/T") (texcoord 0)) rgb)))
                       "return X;"))))"};
    ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
    auto artifact{serialize(*analysis.result, analysis.strings, "x", std::string(64, '0'))};
    ASSERT_TRUE(artifact.has_value()) << artifact.error();
    auto const decoded{deserialize(*artifact)};
    ASSERT_TRUE(decoded.has_value()) << decoded.error();
    auto const& nodes{decoded->material().get().nodes};
    ASSERT_EQ(nodes.size(), 6u);
    ASSERT_EQ(nodes.kind(NodeHandle{0}), NodeKind::per_instance_custom_data);
    EXPECT_EQ(nodes.instance_data_index(NodeHandle{0}), std::numeric_limits<std::int32_t>::max());

    auto wrong_version{*artifact};
    ASSERT_EQ(wrong_version[8], 8);
    wrong_version[8] = 7;
    auto const rejected{deserialize(wrong_version)};
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error(), "unsupported MaterialGen artifact version");

    // Version 8 offsets for this six-node fixture with one-byte source paths.
    ASSERT_GT(artifact->size(), 543u);
    ASSERT_EQ((*artifact)[172], static_cast<std::uint8_t>(NodeKind::per_instance_custom_data));
    ASSERT_EQ((*artifact)[283], static_cast<std::uint8_t>(NodeKind::texture_coordinate));
    ASSERT_EQ((*artifact)[331], static_cast<std::uint8_t>(NodeKind::sample));
    ASSERT_EQ((*artifact)[393], static_cast<std::uint8_t>(NodeKind::component_mask));
    ASSERT_EQ((*artifact)[456], static_cast<std::uint8_t>(NodeKind::custom));

    auto reject_keyword = [&](std::size_t offset,
                              LanguageKeyword expected,
                              LanguageKeyword replacement) {
        SCOPED_TRACE(offset);
        auto bytes{*artifact};
        ASSERT_EQ(bytes[offset] | (bytes[offset + 1] << 8), static_cast<std::uint16_t>(expected));
        bytes[offset] = static_cast<std::uint8_t>(replacement);
        bytes[offset + 1] = static_cast<std::uint8_t>(static_cast<std::uint16_t>(replacement) >> 8);
        EXPECT_FALSE(deserialize(bytes).has_value());
    };
    reject_keyword(173, LanguageKeyword::float_, LanguageKeyword::float2);
    reject_keyword(391, LanguageKeyword::linear_color, LanguageKeyword::linear_grayscale);
    reject_keyword(542, LanguageKeyword::float3, LanguageKeyword::float4);

    // Keep the rest of the artifact aligned when adding an earlier input to a leaf or unary node.
    auto reject_extra_input = [&](std::size_t count_offset, std::uint8_t expected) {
        SCOPED_TRACE(count_offset);
        auto bytes{*artifact};
        ASSERT_EQ(bytes[count_offset], expected);
        auto const end{count_offset + 8 + expected * 8u};
        ++bytes[count_offset];
        bytes.insert(bytes.begin() + end, 8, 0);
        EXPECT_FALSE(deserialize(bytes).has_value());
    };
    reject_extra_input(286, 0);
    reject_extra_input(396, 1);

    auto index_overflow{*artifact};
    ASSERT_EQ(index_overflow[219], 0x7f);
    std::fill_n(index_overflow.begin() + 216, 3, 0);
    index_overflow[219] = 0x80;
    EXPECT_FALSE(deserialize(index_overflow).has_value());
    auto bad_flag{*artifact};
    ASSERT_EQ(bad_flag[147], 0);
    bad_flag[147] = 2;
    EXPECT_FALSE(deserialize(bad_flag).has_value());
    for (auto const length : {3u, 146u, 218u, 392u, 543u}) {
        SCOPED_TRACE(length);
        EXPECT_FALSE(deserialize(std::span{*artifact}.first(length)).has_value());
    }
    artifact->push_back(0);
    EXPECT_FALSE(deserialize(*artifact).has_value());
}

TEST(MaterialFrontend, LowersWorldSurfaceSettingsInstanceDataAndOpacity) {
    std::filesystem::path const source_path{
        "Plugins/SpaceGame/Source/SpaceGamePresentation/Private/materials/SoftTargetWorld.lispb"};
    lispb::Compiler compiler;
    auto const project{lispb::load_project(compiler.storage().syntax, "../lispb/project.lispb")};
    auto const module{project.find_module("world-soft-target-material")};
    ASSERT_TRUE(module.has_value());
    AnalyzedMaterial const analysis{source_path.generic_string(),
                                    compiler.expand(project, *module)};
    ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
    auto const& material{analysis.result->get()};
    auto const node_handles{material.nodes.handles()};
    EXPECT_EQ(material.settings.domain, lispb::LanguageKeyword::surface);
    EXPECT_EQ(material.settings.blend_mode, lispb::LanguageKeyword::translucent);
    EXPECT_EQ(material.settings.shading_model, lispb::LanguageKeyword::unlit);
    EXPECT_TRUE(material.settings.flags.two_sided());
    EXPECT_TRUE(material.settings.flags.disable_depth_test());
    EXPECT_TRUE(material.settings.flags.used_with_instanced_static_meshes());
    ASSERT_EQ(material.parameters.size(), 16);
    auto const parameter_ids{material.parameters.handles()};
    auto const filaments{std::ranges::find_if(parameter_ids, [&](ParameterId parameter) {
        return analysis.strings.view(material.parameters.name[parameter.value]) ==
               "EnergyFilaments";
    })};
    ASSERT_NE(filaments, parameter_ids.end());
    EXPECT_EQ(material.parameters.texture_sampler_type[(*filaments).value],
              lispb::LanguageKeyword::linear_grayscale);
    auto const flow{std::ranges::find_if(parameter_ids, [&](ParameterId parameter) {
        return analysis.strings.view(material.parameters.name[parameter.value]) == "EnergyFlow";
    })};
    ASSERT_NE(flow, parameter_ids.end());
    EXPECT_EQ(material.parameters.texture_sampler_type[(*flow).value],
              lispb::LanguageKeyword::linear_color);
    for (unsigned instance_data_index{}; instance_data_index < 6; ++instance_data_index) {
        EXPECT_TRUE(std::ranges::any_of(node_handles, [&](NodeHandle node) {
            return material.nodes.kind(node) == NodeKind::per_instance_custom_data &&
                   material.nodes.instance_data_index(node) == instance_data_index;
        }));
    }
    EXPECT_GT(node_count(material, NodeKind::time), 0);
    EXPECT_GT(node_count(material, NodeKind::saturate), 0);
    EXPECT_GT(node_count(material, NodeKind::lerp), 0);
    EXPECT_EQ(node_count(material, NodeKind::custom), 2);
    ASSERT_EQ(material.outputs.size(), 2);
    EXPECT_EQ(material.outputs.kind[1], lispb::LanguageKeyword::opacity);

    auto const bytes{serialize(*analysis.result,
                               analysis.strings,
                               source_path.generic_string(),
                               "0000000000000000000000000000000000000000000000000000000000000000")};
    ASSERT_TRUE(bytes.has_value()) << bytes.error();
    auto const package{
        std::ranges::search(*bytes, analysis.strings.view(material.settings.package_path))};
    ASSERT_FALSE(package.empty());
    auto const settings_bytes{std::span{package.end(), bytes->end()}};
    constexpr std::array<std::uint8_t, 11> expected_settings{
        static_cast<std::uint8_t>(lispb::LanguageKeyword::surface),
        static_cast<std::uint8_t>(static_cast<std::uint16_t>(lispb::LanguageKeyword::surface) >> 8),
        static_cast<std::uint8_t>(lispb::LanguageKeyword::translucent),
        static_cast<std::uint8_t>(static_cast<std::uint16_t>(lispb::LanguageKeyword::translucent) >>
                                  8),
        static_cast<std::uint8_t>(lispb::LanguageKeyword::unlit),
        static_cast<std::uint8_t>(static_cast<std::uint16_t>(lispb::LanguageKeyword::unlit) >> 8),
        1,
        1,
        1,
        0,
        0,
    };
    ASSERT_GE(settings_bytes.size(), expected_settings.size());
    EXPECT_TRUE(
        std::ranges::equal(settings_bytes.first(expected_settings.size()), expected_settings));

    auto const decoded{deserialize(*bytes)};
    ASSERT_TRUE(decoded.has_value()) << decoded.error();
    auto const& roundtrip{decoded->material().get()};
    EXPECT_EQ(roundtrip.settings.domain, lispb::LanguageKeyword::surface);
    EXPECT_EQ(roundtrip.settings.shading_model, lispb::LanguageKeyword::unlit);
    EXPECT_TRUE(roundtrip.settings.flags.used_with_instanced_static_meshes());
    EXPECT_EQ(roundtrip.parameters.size(), 16);
    EXPECT_GT(node_count(roundtrip, NodeKind::time), 0);
}

TEST(MaterialFrontend, LowersTimeTrigDynamicVectorsAndNaryArithmetic) {
    constexpr std::string_view source{R"(
(material M_Pulse
  (asset "/Game/Generated/Materials/M_Pulse") (domain ui) (blend additive)
  (parameter color Colour 0.8 0.6 0.2 1.0)
  (parameter scalar Speed (/ 4.0 2.))
  (parameter scalar Intensity 4.0)
  (let phase `(* (time) Speed))
  (let pulse `(* ,(/ 1.0 2.0) (+ 1.0 (sin phase))))
  (let offset `(cos phase))
  (let tint `(float3 pulse offset 1.0))
  (emissive `(* tint Intensity 1.0 1.0))))"};
    AnalyzedMaterial const analysis{"pulse.scm", source};
    ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
    auto const& material{analysis.result->get()};

    auto const emissive{material.outputs.node.front()};
    EXPECT_EQ(material.nodes.kind(emissive), NodeKind::multiply);
    auto const emissive_inputs{material.nodes.inputs(emissive)};
    ASSERT_EQ(emissive_inputs.size(), 4);
    auto const tint{emissive_inputs.front()};
    ASSERT_EQ(material.nodes.kind(tint), NodeKind::vector_constructor);
    auto const tint_inputs{material.nodes.inputs(tint)};
    ASSERT_EQ(tint_inputs.size(), 3);
    EXPECT_EQ(material.nodes.kind(tint_inputs[0]), NodeKind::multiply);
    auto const offset{tint_inputs[1]};
    ASSERT_EQ(material.nodes.kind(offset), NodeKind::cosine);
    auto const offset_inputs{material.nodes.inputs(offset)};
    ASSERT_EQ(offset_inputs.size(), 1);
    EXPECT_EQ(material.nodes.kind(offset_inputs.front()), NodeKind::multiply);
    EXPECT_GT(node_count(material, NodeKind::time), 0);
    EXPECT_GT(node_count(material, NodeKind::sine), 0);
}

TEST(MaterialFrontend, SupportsEveryNumericExpressionAndPropagatesTypes) {
    constexpr std::string_view source{R"(
(material M_Forms
  (asset "/Game/Generated/Materials/M_Forms") (domain ui) (blend additive)
  (parameter texture Tex "/Game/T")
  (let uv `(texcoord 1))
  (let two `(float2 1 2))
  (let three `(float3 1 2 3))
  (let four `(float4 1 2 3 4))
  (let add `(+ three 1))
  (let sub `(- add 1))
  (let mul `(* sub 2))
  (let div `(/ mul 2))
  (let mixed `(lerp div three 0.5))
  (let clipped `(saturate mixed))
  (let sampled `(sample Tex uv))
  (emissive `(custom float3 ((Value float3 clipped) (Pixels float4 sampled))
              "return Value + Pixels.rgb * 0;"))))"};
    AnalyzedMaterial const analysis{"forms.scm", source};
    ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
    auto const& material{analysis.result->get()};
    EXPECT_EQ(material.nodes.type(NodeHandle{2}), lispb::LanguageKeyword::float2);
    EXPECT_EQ(material.nodes.type(NodeHandle{3}), lispb::LanguageKeyword::float3);
    EXPECT_EQ(material.nodes.type(NodeHandle{4}), lispb::LanguageKeyword::float4);
    auto const inputs{material.nodes.inputs(material.outputs.node.front())};
    ASSERT_EQ(inputs.size(), 2);
    EXPECT_EQ(material.nodes.kind(inputs[1]), NodeKind::sample);
    EXPECT_EQ(material.nodes.type(inputs[1]), lispb::LanguageKeyword::float4);
}

TEST(MaterialFrontend, DirectEvaluatedAndMacroNumericConstantsAgree) {
    constexpr std::string_view source{R"(
(defmacro numeric-binding ()
  `(let generated ,(+ 16777216f32 1e0f32)))
(material M_Numbers
  (asset "/Game/Generated/Materials/M_Numbers") (domain ui) (blend additive)
  (let direct 16777217f32)
  (let evaluated (+ 16777216f32 1e0f32))
  (numeric-binding)
  (let vector `(float4 010 -0B10 +1E2f32 16777217f64))
  (emissive `(float3 direct evaluated generated)))
)"};
    AnalyzedMaterial const analysis{"numbers.lispb", source};
    ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
    auto const& material{analysis.result->get()};
    auto const components{material.nodes.inputs(material.outputs.node.front())};
    ASSERT_EQ(components.size(), 3);
    for (auto const node : components) {
        ASSERT_EQ(material.nodes.kind(node), NodeKind::constant);
        EXPECT_EQ(material.nodes.constant(node, 0), 16777216.);
    }

    auto const handles{material.nodes.handles()};
    auto const vector{std::ranges::find_if(handles, [&](NodeHandle node) {
        return material.nodes.kind(node) == NodeKind::constant &&
               material.nodes.type(node) == lispb::LanguageKeyword::float4;
    })};
    ASSERT_NE(vector, handles.end());
    EXPECT_EQ(material.nodes.constant(*vector, 0), 10.);
    EXPECT_EQ(material.nodes.constant(*vector, 1), -2.);
    EXPECT_EQ(material.nodes.constant(*vector, 2), 100.);
    EXPECT_EQ(material.nodes.constant(*vector, 3), 16777217.);
}

TEST(MaterialFrontend, RejectsInvalidNumericLiteralsInsideQuotedExpressions) {
    for (auto const literal : {"0o10", "0b102", "5.0f", "1e+f64", "1e400"}) {
        SCOPED_TRACE(literal);
        auto const source{std::string{"(material M (asset \"/Game/Generated/Materials/M\") "
                                      "(domain ui) (blend additive) (emissive '(float3 0 0 "} +
                          literal + ")))"};
        EXPECT_THROW(AnalyzedMaterial("invalid.lispb", source), lispb::SourceError);
    }
}

TEST(MaterialFrontend, LowersMigratedMaterialsToNativeScaffoldingAndTypedShaderLeaves) {
    std::filesystem::path const experiments{
        "Plugins/SandboxExperiments/Source/SbxShadersExperiments/Private/materials"};
    for (auto const& source_path :
         {experiments / "RadarDisplay.lispb",
          experiments / "EnergyShield.lispb",
          experiments / "SpaceEnergyFieldDisplay.lispb",
          std::filesystem::path{"Source/Sandbox/materials/GlowingCross.lispb"},
          experiments / "VertexRipple.lispb",
          experiments / "ConstructionSpawn.lispb",
          experiments / "PlanetAtmosphere.lispb",
          experiments / "PlanetSurface.lispb",
          experiments / "TacticalScan.lispb"}) {
        SCOPED_TRACE(source_path.generic_string());
        AnalyzedMaterial const analysis{source_path.generic_string(), read(source_path)};
        ASSERT_TRUE(analysis.result.has_value()) << analysis.result.error().message;
        auto const& material{analysis.result->get()};
        EXPECT_TRUE(material.settings.flags.adopt_existing());

        auto const name{source_path.filename()};
        if (name == "EnergyShield.lispb") {
            EXPECT_GT(node_count(material, NodeKind::subtract), 0);
            EXPECT_TRUE(std::ranges::any_of(material.nodes.handles(), [&](NodeHandle node) {
                return material.nodes.kind(node) == NodeKind::shader_call &&
                       analysis.strings.view(material.nodes.shader_function(node)) ==
                           "sbx_energy_shield";
            }));
        } else if (name == "GlowingCross.lispb") {
            EXPECT_EQ(node_count(material, NodeKind::custom), 0);
            EXPECT_EQ(node_count(material, NodeKind::shader_call), 0);
            EXPECT_GT(node_count(material, NodeKind::texture_object), 0);
        } else if (name == "ConstructionSpawn.lispb") {
            EXPECT_EQ(material.settings.blend_mode, lispb::LanguageKeyword::masked);
            EXPECT_GT(node_count(material, NodeKind::transform_position), 0);
            EXPECT_TRUE(std::ranges::any_of(material.outputs.handles(), [&](OutputId output) {
                return material.outputs.kind[output.value] == lispb::LanguageKeyword::opacity_mask;
            }));
        } else if (name == "TacticalScan.lispb") {
            EXPECT_EQ(material.settings.domain, lispb::LanguageKeyword::post_process);
            EXPECT_EQ(node_count(material, NodeKind::scene_texture), 2);
        }
    }
}

TEST(MaterialIR, RejectsMalformedNodesWithoutConsumingHandles) {
    using lispb::LanguageKeyword;
    lispb::Strings strings;
    Nodes nodes;
    auto const uv{nodes.add_texture_coordinate({}, 0)};
    ASSERT_TRUE(uv.has_value());
    for (auto const invalid : {NodeHandle{}, NodeHandle{1}}) {
        EXPECT_FALSE(nodes.add_expression(NodeKind::add, {}, std::array{*uv, invalid}).has_value());
    }
    EXPECT_FALSE(nodes.add_expression(NodeKind::add, {}, std::array{*uv}).has_value());
    EXPECT_FALSE(nodes.add_expression(NodeKind::sine, {}, std::array{*uv}).has_value());
    EXPECT_FALSE(nodes.add_component_mask(strings, {}, *uv, strings.intern("b")).has_value());

    auto const name{strings.intern("UV")};
    auto const code{strings.intern("return UV;")};
    auto const input{NamedInput{name, LanguageKeyword::float2, *uv}};
    EXPECT_FALSE(
        nodes.add_custom(strings, LanguageKeyword::float2, {}, std::array{input, input}, {}, code)
            .has_value());
    auto const mismatched{NamedInput{name, LanguageKeyword::float_, *uv}};
    EXPECT_FALSE(
        nodes.add_custom(strings, LanguageKeyword::float2, {}, std::array{mismatched}, {}, code)
            .has_value());

    constexpr std::uint64_t maximum{std::numeric_limits<std::int32_t>::max()};
    EXPECT_FALSE(nodes.add_per_instance_custom_data({}, maximum + 1).has_value());
    EXPECT_EQ(nodes.size(), 1u);
    auto const instance{nodes.add_per_instance_custom_data({}, maximum)};
    ASSERT_TRUE(instance.has_value());
    EXPECT_EQ(instance->value, 1u);
    EXPECT_EQ(nodes.instance_data_index(*instance), maximum);
}

class MaterialFrontendFailure : public testing::TestWithParam<std::string_view> {};

TEST_P(MaterialFrontendFailure, RejectsInvalidSource) {
    AnalyzedMaterial const analysis{"invalid.scm", GetParam()};
    ASSERT_FALSE(analysis.result.has_value());
    auto const& diagnostic{analysis.result.error()};
    if (!diagnostic.path.empty()) {
        EXPECT_EQ(diagnostic.path, "invalid.scm");
    }
    EXPECT_GT(diagnostic.line, 0);
    EXPECT_GT(diagnostic.column, 0);
}

INSTANTIATE_TEST_SUITE_P(
    SemanticErrors,
    MaterialFrontendFailure,
    testing::Values(
        "(unknown M)",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `missing))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (domain ui) "
        "(blend additive) (emissive `(float3 1 1 1)))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(parameter scalar X 1.0) (parameter scalar X 2.0) (emissive `(float3 1 1 1)))",
        "(material M (asset \"/Game/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(float3 1 1 1)))",
        "(material M (asset \"/Game/Generated/Materials/Other\") (domain ui) (blend additive) "
        "(emissive `(float3 1 1 1)))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(parameter texture T \"/Missing/T\") (emissive `(float3 1 1 1)))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(parameter texture T \"/Game/T\") (emissive `(+ T 1)))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(sample (float4 1 1 1 1) (float2 0 0))))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(float2 1 1)))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(custom float3 ((X float 1) (X float 2)) \"return 0;\")))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(custom texture () \"return 0;\")))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(custom float3 () \"\")))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(float3 (sin (float2 1 2)) 1 1)))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(float3 (time 1) 1 1)))",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(float3 (+ 1) 1 1)))"));

}
}
