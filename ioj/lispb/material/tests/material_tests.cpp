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
#include <material_gen/NamedNodes.h>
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
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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
    AnalyzedMaterial(std::string_view path, std::string_view source) {
        lispb::Diagnostics parser_diagnostics{strings};
        lispb::Sources sources{strings, parser_diagnostics};
        lispb::Syntax syntax{strings, sources};
        auto const file{sources.add(path, source)};
        auto const forms{syntax.forms(lispb::expand_source(syntax, file))};
        if (forms.size() != 1) {
            ADD_FAILURE() << "expected one expanded material declaration";
            return;
        }
        diagnostics =
            analyze_declaration(syntax, file, forms.front(), {nullptr, resolve}, material);
    }

    lispb::Strings strings;
    MaterialIR material{strings};
    std::vector<Diagnostic> diagnostics;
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
    AnalyzedMaterial const result{source_path.generic_string(), read(source_path)};
    ASSERT_TRUE(result.diagnostics.empty()) << result.diagnostics.front().message;
    auto const& material{result.material};
    auto const node_handles{material.nodes.handles()};
    EXPECT_EQ(material.text(material.settings.name), "M_UiGlowComposite");
    EXPECT_EQ(material.text(material.settings.package_path),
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
    ASSERT_EQ(material.nodes.custom_inputs(*custom).size(), 2);
    EXPECT_EQ(
        material.text(
            material.nodes.input_declarations.name[material.nodes.custom_inputs(*custom)[1].value]),
        "CoreAlpha");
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
    ASSERT_TRUE(analysis.diagnostics.empty()) << analysis.diagnostics.front().message;
    auto const& material{analysis.material};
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
    ASSERT_TRUE(analysis.diagnostics.empty()) << analysis.diagnostics.front().message;
    auto const source_bytes{
        std::span{reinterpret_cast<std::uint8_t const*>(source.data()), source.size()}};
    auto const relative_path{source_path.generic_string()};
    auto const source_hash{sha256(source_bytes)};
    auto const& material{analysis.material};

    auto const first{serialize(material, relative_path, source_hash)};
    auto const second{serialize(material, relative_path, source_hash)};
    ASSERT_TRUE(first.has_value()) << first.error();
    ASSERT_TRUE(second.has_value()) << second.error();
    EXPECT_EQ(*first, *second);

    auto const decoded{deserialize(*first)};
    ASSERT_TRUE(decoded.has_value()) << decoded.error();
    EXPECT_EQ(decoded->material.text(decoded->source_path), relative_path);
    EXPECT_EQ(decoded->material.text(decoded->source_hash), source_hash);
    EXPECT_EQ(decoded->material.text(decoded->material.settings.name), "M_UiGlowComposite");
    EXPECT_EQ(decoded->material.parameters.size(), 4);
    EXPECT_GT(node_count(decoded->material, NodeKind::component_mask), 0);
}

TEST(CompiledMaterial, RejectsWrongVersionCorruptionAndTrailingData) {
    std::vector<std::uint8_t> truncated{'S', 'B', 'X'};
    EXPECT_FALSE(deserialize(truncated).has_value());

    AnalyzedMaterial const analysis{
        "source.scm",
        "(material M (asset \"/Game/Generated/Materials/M\") (domain ui) (blend additive) "
        "(emissive `(float3 1 1 1)))"};
    ASSERT_TRUE(analysis.diagnostics.empty()) << analysis.diagnostics.front().message;
    auto artifact{serialize(analysis.material,
                            "source.scm",
                            "0000000000000000000000000000000000000000000000000000000000000000")};
    ASSERT_TRUE(artifact.has_value());
    auto wrong_version{*artifact};
    wrong_version[8] = 6;
    auto const rejected{deserialize(wrong_version)};
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error(), "unsupported MaterialGen artifact version");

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
    AnalyzedMaterial const result{source_path.generic_string(), compiler.expand(project, *module)};
    ASSERT_TRUE(result.diagnostics.empty()) << result.diagnostics.front().message;
    auto const& material{result.material};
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
        return material.text(material.parameters.name[parameter.value]) == "EnergyFilaments";
    })};
    ASSERT_NE(filaments, parameter_ids.end());
    EXPECT_EQ(material.parameters.texture_sampler_type[(*filaments).value],
              lispb::LanguageKeyword::linear_grayscale);
    auto const flow{std::ranges::find_if(parameter_ids, [&](ParameterId parameter) {
        return material.text(material.parameters.name[parameter.value]) == "EnergyFlow";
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

    auto const bytes{serialize(material,
                               source_path.generic_string(),
                               "0000000000000000000000000000000000000000000000000000000000000000")};
    ASSERT_TRUE(bytes.has_value()) << bytes.error();
    auto const package{std::ranges::search(*bytes, material.text(material.settings.package_path))};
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
    EXPECT_EQ(decoded->material.settings.domain, lispb::LanguageKeyword::surface);
    EXPECT_EQ(decoded->material.settings.shading_model, lispb::LanguageKeyword::unlit);
    EXPECT_TRUE(decoded->material.settings.flags.used_with_instanced_static_meshes());
    EXPECT_EQ(decoded->material.parameters.size(), 16);
    EXPECT_GT(node_count(decoded->material, NodeKind::time), 0);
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
    AnalyzedMaterial const result{"pulse.scm", source};
    ASSERT_TRUE(result.diagnostics.empty()) << result.diagnostics.front().message;
    auto const& material{result.material};

    auto const binding_ids{material.bindings.handles()};
    auto const find_binding{[&](std::string_view const name) -> NodeHandle {
        auto const binding{std::ranges::find_if(binding_ids, [&](NamedNodeId candidate) {
            return material.text(material.bindings.name[candidate.value]) == name;
        })};
        EXPECT_NE(binding, binding_ids.end());
        return material.bindings.node[(*binding).value];
    }};

    EXPECT_EQ(material.nodes.kind(find_binding("phase")), NodeKind::multiply);
    EXPECT_EQ(material.nodes.kind(find_binding("pulse")), NodeKind::multiply);
    EXPECT_EQ(material.nodes.kind(find_binding("offset")), NodeKind::cosine);
    EXPECT_EQ(material.nodes.kind(find_binding("tint")), NodeKind::vector_constructor);
    EXPECT_GT(node_count(material, NodeKind::time), 0);
    EXPECT_GT(node_count(material, NodeKind::sine), 0);
    auto const emissive{material.outputs.node.front()};
    EXPECT_EQ(material.nodes.kind(emissive), NodeKind::multiply);
    EXPECT_EQ(material.nodes.inputs(emissive).size(), 4);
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
    AnalyzedMaterial const result{"forms.scm", source};
    ASSERT_TRUE(result.diagnostics.empty()) << result.diagnostics.front().message;
    auto const& material{result.material};
    EXPECT_EQ(material.nodes.type(NodeHandle{2}), lispb::LanguageKeyword::float2);
    EXPECT_EQ(material.nodes.type(NodeHandle{3}), lispb::LanguageKeyword::float3);
    EXPECT_EQ(material.nodes.type(NodeHandle{4}), lispb::LanguageKeyword::float4);
    auto const binding_ids{material.bindings.handles()};
    auto const sampled{std::ranges::find_if(binding_ids, [&](NamedNodeId binding) {
        return material.text(material.bindings.name[binding.value]) == "sampled";
    })};
    ASSERT_NE(sampled, binding_ids.end());
    EXPECT_EQ(material.nodes.kind(material.bindings.node[(*sampled).value]), NodeKind::sample);
    EXPECT_EQ(material.nodes.type(material.bindings.node[(*sampled).value]),
              lispb::LanguageKeyword::float4);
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
    AnalyzedMaterial const result{"numbers.lispb", source};
    ASSERT_TRUE(result.diagnostics.empty()) << result.diagnostics.front().message;
    auto const& material{result.material};
    ASSERT_EQ(material.bindings.node.size(), 4u);
    for (auto const node : std::span{material.bindings.node}.first(3)) {
        ASSERT_EQ(material.nodes.kind(node), NodeKind::constant);
        EXPECT_EQ(material.nodes.constant(node, 0), 16777216.);
    }

    auto const vector{material.bindings.node.back()};
    ASSERT_EQ(material.nodes.kind(vector), NodeKind::constant);
    EXPECT_EQ(material.nodes.type(vector), lispb::LanguageKeyword::float4);
    EXPECT_EQ(material.nodes.constant(vector, 0), 10.);
    EXPECT_EQ(material.nodes.constant(vector, 1), -2.);
    EXPECT_EQ(material.nodes.constant(vector, 2), 100.);
    EXPECT_EQ(material.nodes.constant(vector, 3), 16777217.);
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
        AnalyzedMaterial const result{source_path.generic_string(), read(source_path)};
        ASSERT_TRUE(result.diagnostics.empty()) << result.diagnostics.front().message;
        auto const& material{result.material};
        EXPECT_TRUE(material.settings.flags.adopt_existing());

        auto const name{source_path.filename()};
        if (name == "EnergyShield.lispb") {
            EXPECT_GT(node_count(material, NodeKind::subtract), 0);
            EXPECT_TRUE(std::ranges::any_of(material.nodes.handles(), [&](NodeHandle node) {
                return material.nodes.kind(node) == NodeKind::shader_call &&
                       material.text(material.nodes.shader_function(node)) == "sbx_energy_shield";
            }));
        } else if (name == "GlowingCross.lispb") {
            EXPECT_EQ(node_count(material, NodeKind::custom), 0);
            EXPECT_EQ(node_count(material, NodeKind::shader_call), 0);
            EXPECT_GT(node_count(material, NodeKind::texture_object), 0);
        } else if (name == "ConstructionSpawn.lispb") {
            EXPECT_EQ(material.settings.blend_mode, lispb::LanguageKeyword::masked);
            EXPECT_GT(node_count(material, NodeKind::transform_position), 0);
            EXPECT_TRUE(std::ranges::any_of(material.outputs.handles(), [&](NamedNodeId output) {
                return material.outputs.kind[output.value] == lispb::LanguageKeyword::opacity_mask;
            }));
        } else if (name == "TacticalScan.lispb") {
            EXPECT_EQ(material.settings.domain, lispb::LanguageKeyword::post_process);
            EXPECT_EQ(node_count(material, NodeKind::scene_texture), 2);
        }
    }
}

TEST(MaterialIR, RejectsForgedForwardHandlesAndMalformedNodes) {
    lispb::Strings strings;
    MaterialIR material{strings};
    material.settings.name = material.intern("M_Invalid");
    material.settings.package_path = material.intern("/Game/Generated/Materials/M_Invalid");
    material.nodes.add(NodeKind::add,
                       lispb::LanguageKeyword::float_,
                       {},
                       std::array{NodeHandle{1}, NodeHandle{1}});
    material.outputs.append(lispb::LanguageKeyword::emissive, {0}, {});
    EXPECT_FALSE(validate(material).empty());
}

class MaterialFrontendFailure : public testing::TestWithParam<std::string_view> {};

TEST_P(MaterialFrontendFailure, RejectsInvalidSource) {
    AnalyzedMaterial const result{"invalid.scm", GetParam()};
    ASSERT_FALSE(result.diagnostics.empty());
    auto const& diagnostic{result.diagnostics.front()};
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
