#include <lispb/material_analysis.h>

#include <lispb/diagnostic_severity.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/project_loader.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/token_kind.h>
#include <material_gen/CustomInputs.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/Indices.h>
#include <material_gen/material_type_rules.h>
#include <material_gen/MaterialIR.h>
#include <material_gen/NamedNodes.h>
#include <material_gen/NodeKind.h>
#include <material_gen/Nodes.h>
#include <material_gen/Parameters.h>
#include <material_gen/SourceSpan.h>
#include <material_gen/TextureResolver.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace material_synth {
namespace {

using lispb::FormId;
using ParserSourceSpan = lispb::SourceSpan;
using lispb::TokenKind;

auto evaluated_index(lispb::Syntax& syntax, FormId form) -> std::optional<std::uint64_t> {
    auto& evaluator{syntax.evaluator()};
    auto const id{evaluator.evaluate(form)};
    if (id.kind() != lispb::ValueKind::integer) {
        return std::nullopt;
    }
    auto const value{evaluator.integer(id)};
    if (value.negative) {
        return std::nullopt;
    }
    return value.magnitude;
}

auto evaluated_number(lispb::Syntax& syntax, FormId form) -> std::optional<double> {
    auto& evaluator{syntax.evaluator()};
    auto const id{evaluator.evaluate(form)};
    if (!evaluator.is_float(id)) {
        return std::nullopt;
    }
    return evaluator.float_as_double(id);
}

auto material_number(lispb::SignedMagnitude integer) -> double {
    auto const magnitude{static_cast<double>(integer.magnitude)};
    return integer.negative ? -magnitude : magnitude;
}

auto literal_number(lispb::Syntax const& syntax, FormId form) -> std::optional<double> {
    switch (syntax.kind(form)) {
        case TokenKind::integer:
            return material_number(syntax.literal_integer(form));
        case TokenKind::float32:
            return static_cast<double>(syntax.literal_float32(form));
        case TokenKind::float64:
            return syntax.literal_float64(form);
        default:
            return std::nullopt;
    }
}

class Analyzer {
  public:
    Analyzer(lispb::Syntax& syntax,
             lispb::SourceFileId const source,
             TextureResolver const resolver,
             MaterialIR& material)
        : syntax_{syntax}
        , source_{source}
        , resolver_{resolver}
        , material_{material}
        , diagnostic_begin_{syntax.sources().diagnostics().size()} {
        assert(material.strings == &syntax.strings());
    }

    auto analyze_declaration(lispb::FormId declaration) -> std::vector<Diagnostic> {
        if (syntax_.head_keyword(declaration) != lispb::LanguageKeyword::material) {
            fail(syntax_.token_span(declaration), "expected a material declaration");
            return collect_diagnostics();
        }
        try {
            parse_material(declaration);
        } catch (lispb::SourceError const&) {
            return collect_diagnostics();
        }
        auto diagnostics{collect_diagnostics()};
        return diagnostics.empty() ? validate(material_) : diagnostics;
    }
  private:
    // Export diagnostics only at the standalone material API boundary.
    auto collect_diagnostics() const -> std::vector<Diagnostic> {
        auto const& diagnostics{syntax_.sources().diagnostics()};
        std::vector<Diagnostic> result;
        auto const count{diagnostics.size()};
        for (auto index{diagnostic_begin_}; index < count; ++index) {
            auto const id{lispb::DiagnosticId{static_cast<std::uint32_t>(index)}};
            auto const location{syntax_.sources().location(diagnostics.span(id))};
            result.push_back({std::string{location.path},
                              location.line,
                              location.column,
                              std::string{diagnostics.message(id)}});
        }
        return result;
    }

    auto material_span(ParserSourceSpan const& span) -> SourceSpan {
        auto const location{syntax_.sources().location(span)};
        if (span.file.value >= span_paths_.size()) {
            span_paths_.resize(span.file.value + 1);
        }
        auto& path{span_paths_[span.file.value]};
        if (!path.value) {
            auto directory{syntax_.sources().filesystem_path(source_).parent_path()};
            auto relative{
                syntax_.sources().filesystem_path(span.file).lexically_relative(directory)};
            path = relative.empty() ? syntax_.sources().path_id(span.file)
                                    : material_.intern(relative.generic_string());
        }
        return {location.line,
                location.column,
                path,
                material_.intern(syntax_.sources().expansion_text(span))};
    }

    void fail(ParserSourceSpan const& span, std::string_view message) {
        syntax_.sources().diagnostics().add(lispb::DiagnosticSeverity::error, span, message);
    }

    auto atom(FormId const form, std::string_view const purpose)
        -> std::optional<std::string_view> {
        if (syntax_.is_list(form) || !syntax_.is_bare(form)) {
            fail(syntax_.token_span(form), std::format("{} must be a symbol", purpose));
            return std::nullopt;
        }
        return syntax_.text(form);
    }

    void parse_material(FormId const form) {
        if (syntax_.children(form).size() < 2) {
            fail(syntax_.token_span(form), "material requires a name");
            return;
        }
        auto const name{atom(syntax_.children(form)[1], "material name")};
        if (!name || !syntax_.spelling(syntax_.child(form, 1)).identifier()) {
            if (name) {
                fail(syntax_.token_span(syntax_.children(form)[1]), "invalid material identifier");
            }
            return;
        }
        material_.settings.name = syntax_.identifier(syntax_.children(form)[1]);

        std::vector<lispb::LanguageKeyword> clauses;
        clauses.reserve(lispb::language_keyword_material_singleton_values.size());
        auto const count{syntax_.children(form).size()};
        for (std::size_t index{2}; index < count; ++index) {
            auto const clause{syntax_.children(form)[index]};
            auto const head{syntax_.head(clause)};
            if (head.empty()) {
                fail(syntax_.token_span(clause),
                     "material clause must be a list beginning with a symbol");
                continue;
            }
            auto const kind{syntax_.head_keyword(clause)};
            if (!kind || !lispb::is_material_clause(*kind)) {
                fail(syntax_.token_span(clause), std::format("unknown material clause '{}'", head));
                continue;
            }
            if (lispb::is_material_singleton(*kind)) {
                if (std::ranges::contains(clauses, *kind)) {
                    fail(syntax_.token_span(clause),
                         std::format("duplicate material setting '{}'", head));
                    continue;
                }
                clauses.push_back(*kind);
            }
            switch (*kind) {
                case lispb::LanguageKeyword::asset:
                    parse_asset(clause);
                    break;
                case lispb::LanguageKeyword::domain:
                    parse_domain(clause);
                    break;
                case lispb::LanguageKeyword::blend:
                    parse_blend_mode(clause);
                    break;
                case lispb::LanguageKeyword::shading:
                    parse_shading_model(clause);
                    break;
                case lispb::LanguageKeyword::two_sided:
                    material_.settings.flags.set_two_sided(parse_boolean_setting(clause, head));
                    break;
                case lispb::LanguageKeyword::disable_depth_test:
                    material_.settings.flags.set_disable_depth_test(
                        parse_boolean_setting(clause, head));
                    break;
                case lispb::LanguageKeyword::usage:
                    parse_usage(clause);
                    break;
                case lispb::LanguageKeyword::adopt_existing:
                    material_.settings.flags.set_adopt_existing(
                        parse_boolean_setting(clause, head));
                    break;
                case lispb::LanguageKeyword::opacity_mask_clip:
                    parse_opacity_mask_clip(clause);
                    break;
                case lispb::LanguageKeyword::parameter:
                    parse_parameter(clause);
                    break;
                case lispb::LanguageKeyword::let_binding:
                    parse_binding(clause);
                    break;
                default:
                    assert(lispb::is_material_output(*kind));
                    parse_output(clause, *kind);
                    break;
            }
        }
        for (auto const required : lispb::language_keyword_material_required_values) {
            if (!std::ranges::contains(clauses, required)) {
                fail(syntax_.token_span(form),
                     std::format("missing material setting '{}'", to_serialized_string(required)));
            }
        }
    }

    void parse_asset(FormId const form) {
        if (syntax_.children(form).size() != 2 ||
            syntax_.kind(syntax_.children(form)[1]) != TokenKind::string) {
            fail(syntax_.token_span(form), "asset requires one quoted package path");
            return;
        }
        auto const& path{syntax_.text(syntax_.children(form)[1])};
        auto const leaf_position{path.rfind('/')};
        if (path.empty() || path.front() != '/' || path.find('/', 1) == std::string::npos ||
            leaf_position == std::string::npos || leaf_position == path.size() - 1 ||
            path.substr(leaf_position + 1) != material_.text(material_.settings.name) ||
            path.find('.', leaf_position) != std::string::npos) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "asset path must be /<mount>/<path>/<material-name>");
            return;
        }
        material_.settings.package_path = syntax_.text_id(syntax_.children(form)[1]);
    }

    auto setting_value(FormId const form, std::string_view const description)
        -> std::optional<std::string_view> {
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form), std::format("{} requires one value", description));
            return std::nullopt;
        }
        return atom(syntax_.children(form)[1], description);
    }

    void parse_domain(FormId const form) {
        auto const value{setting_value(form, "domain")};
        if (!value) {
            return;
        }
        if (auto const parsed{syntax_.keyword(syntax_.child(form, 1))};
            parsed && lispb::is_material_domain(*parsed)) {
            material_.settings.domain = *parsed;
        } else {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("unknown material domain '{}'", *value));
        }
    }

    void parse_blend_mode(FormId const form) {
        auto const value{setting_value(form, "blend mode")};
        if (!value) {
            return;
        }
        if (auto const parsed{syntax_.keyword(syntax_.child(form, 1))};
            parsed && lispb::is_material_blend(*parsed)) {
            material_.settings.blend_mode = *parsed;
        } else {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("unknown blend mode '{}'", *value));
        }
    }

    void parse_shading_model(FormId const form) {
        auto const value{setting_value(form, "shading model")};
        if (!value) {
            return;
        }
        if (auto const parsed{syntax_.keyword(syntax_.child(form, 1))};
            parsed && lispb::is_material_shading(*parsed)) {
            material_.settings.shading_model = *parsed;
        } else {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("unknown shading model '{}'", *value));
        }
    }

    auto parse_boolean_setting(FormId const form, std::string_view const name) -> bool {
        auto const items{syntax_.children(form)};
        if (items.size() != 2) {
            fail(syntax_.token_span(form), std::format("{} requires one value", name));
            return false;
        }
        auto const value{items[1]};
        if (syntax_.kind(value) != TokenKind::boolean) {
            fail(syntax_.token_span(value), std::format("{} requires 'true' or 'false'", name));
            return false;
        }
        return syntax_.payload(value) != 0;
    }

    void parse_usage(FormId const form) {
        auto const value{setting_value(form, "usage")};
        if (!value) {
            return;
        }
        auto const usage{syntax_.keyword(syntax_.child(form, 1))};
        if (!usage || !lispb::is_material_usage(*usage)) {
            fail(syntax_.token_span(syntax_.child(form, 1)),
                 std::format("unknown material usage '{}'", *value));
            return;
        }
        switch (*usage) {
            case lispb::LanguageKeyword::instanced_static_meshes:
                material_.settings.flags.set_used_with_instanced_static_meshes(true);
                break;
            case lispb::LanguageKeyword::particle_sprites:
                material_.settings.flags.set_used_with_particle_sprites(true);
                break;
            default:
                std::unreachable();
        }
    }

    void parse_opacity_mask_clip(FormId const form) {
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form), "opacity-mask-clip requires one numeric value");
            return;
        }
        auto const value{evaluated_number(syntax_, syntax_.children(form)[1])};
        if (!value || *value < 0.0 || *value > 1.0) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "opacity-mask-clip must be a finite value from 0 to 1");
            return;
        }
        material_.settings.opacity_mask_clip_value = *value;
    }

    void parse_parameter(FormId const form) {
        if (syntax_.children(form).size() < 4) {
            fail(syntax_.token_span(form), "parameter requires a type, name, and default");
            return;
        }
        auto const type_name{atom(syntax_.children(form)[1], "parameter type")};
        auto const name{atom(syntax_.children(form)[2], "parameter name")};
        if (!type_name || !name || !syntax_.spelling(syntax_.child(form, 2)).identifier()) {
            if (name && !syntax_.spelling(syntax_.child(form, 2)).identifier()) {
                fail(syntax_.token_span(syntax_.children(form)[2]), "invalid parameter identifier");
            }
            return;
        }
        auto const kind{syntax_.keyword(syntax_.child(form, 1))};
        if (!kind || !lispb::is_material_parameter_kind(*kind)) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("unknown parameter type '{}'", *type_name));
            return;
        }
        auto const type{*kind == lispb::LanguageKeyword::scalar  ? lispb::LanguageKeyword::float_
                        : *kind == lispb::LanguageKeyword::color ? lispb::LanguageKeyword::float4
                                                                 : lispb::LanguageKeyword::texture};
        if (symbols_.contains(syntax_.identifier(syntax_.children(form)[2]))) {
            fail(syntax_.token_span(syntax_.children(form)[2]),
                 std::format("duplicate parameter or binding '{}'", *name));
            return;
        }
        auto const valid_size{
            type == lispb::LanguageKeyword::float4 ? syntax_.children(form).size() == 7
            : type == lispb::LanguageKeyword::texture
                ? syntax_.children(form).size() == 4 || syntax_.children(form).size() == 6
                : syntax_.children(form).size() == 4};
        if (!valid_size) {
            fail(syntax_.token_span(form), "parameter default has the wrong arity");
            return;
        }

        std::array<double, 4> parameter_defaults{};
        lispb::StringId parameter_texture;
        auto parameter_sampler{lispb::LanguageKeyword::linear_color};
        if (type == lispb::LanguageKeyword::texture) {
            if (syntax_.kind(syntax_.children(form)[3]) != TokenKind::string) {
                fail(syntax_.token_span(syntax_.children(form)[3]),
                     "texture default must be a quoted asset path");
                return;
            }
            auto const resolved{resolve_texture(syntax_.children(form)[3])};
            if (!resolved) {
                return;
            }
            parameter_texture = *resolved;
            if (syntax_.children(form).size() == 6) {
                if (syntax_.kind(syntax_.children(form)[4]) != TokenKind::attribute ||
                    syntax_.keyword(syntax_.children(form)[4]) != lispb::LanguageKeyword::sampler) {
                    fail(syntax_.token_span(syntax_.children(form)[4]),
                         "texture parameter supports only the :sampler option");
                    return;
                }
                auto const sampler{atom(syntax_.children(form)[5], "texture sampler")};
                if (!sampler) {
                    return;
                }
                auto const parsed{syntax_.keyword(syntax_.child(form, 5))};
                if (!parsed || !lispb::is_material_sampler(*parsed)) {
                    fail(syntax_.token_span(syntax_.children(form)[5]),
                         std::format("unknown texture sampler '{}'", *sampler));
                    return;
                }
                parameter_sampler = *parsed;
            }
        } else {
            auto const components{component_count(type)};
            for (std::size_t index{}; index < components; ++index) {
                auto const value{evaluated_number(syntax_, syntax_.children(form)[index + 3])};
                if (!value) {
                    fail(syntax_.token_span(syntax_.children(form)[index + 3]),
                         "parameter default must be finite numeric literals");
                    return;
                }
                parameter_defaults[index] = *value;
            }
        }

        auto const parameter{
            material_.parameters.append(syntax_.identifier(syntax_.children(form)[2]),
                                        type,
                                        parameter_texture,
                                        parameter_sampler,
                                        {},
                                        material_span(syntax_.token_span(form)),
                                        parameter_defaults)};
        auto const node{material_.nodes.add_parameter(
            type, material_span(syntax_.token_span(form)), {}, parameter, parameter_sampler)};
        material_.parameters.node[parameter.value] = node;
        symbols_.emplace(syntax_.identifier(syntax_.children(form)[2]), node);
    }

    void parse_binding(FormId const form) {
        if (syntax_.children(form).size() != 3) {
            fail(syntax_.token_span(form), "let requires a name and expression");
            return;
        }
        auto const name{atom(syntax_.children(form)[1], "binding name")};
        if (!name || !syntax_.spelling(syntax_.child(form, 1)).identifier()) {
            if (name) {
                fail(syntax_.token_span(syntax_.children(form)[1]), "invalid binding identifier");
            }
            return;
        }
        if (symbols_.contains(syntax_.identifier(syntax_.children(form)[1]))) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("binding shadowing is not allowed for '{}'", *name));
            return;
        }
        auto const node{evaluated_expression(syntax_.child(form, 2))};
        if (!node) {
            return;
        }
        symbols_.emplace(syntax_.identifier(syntax_.children(form)[1]), *node);
        material_.bindings.append(syntax_.identifier(syntax_.children(form)[1]),
                                  *node,
                                  material_span(syntax_.token_span(form)));
    }

    void parse_output(FormId const form, lispb::LanguageKeyword const kind) {
        auto const name{to_serialized_string(kind)};
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form), std::format("{} requires one expression", name));
            return;
        }
        if (std::ranges::any_of(material_.outputs.handles(), [&](NamedNodeId output) {
                return material_.outputs.kind[output.value] == kind;
            })) {
            fail(syntax_.token_span(form), std::format("duplicate {} output", name));
            return;
        }
        auto const node{evaluated_expression(syntax_.child(form, 1))};
        if (node) {
            material_.outputs.append(kind, *node, material_span(syntax_.token_span(form)));
        }
    }

    auto scalar_constant(FormId form, double value) -> NodeHandle {
        return material_.nodes.add_constant(lispb::LanguageKeyword::float_,
                                            material_span(syntax_.span(form)),
                                            {},
                                            std::array{value});
    }

    auto evaluated_expression(FormId form) -> std::optional<NodeHandle> {
        auto& evaluator{syntax_.evaluator()};
        auto const id{evaluator.evaluate(form)};
        using lispb::ValueKind;
        if (id.kind() == ValueKind::syntax) {
            return expression(evaluator.quoted(id));
        }
        if (id.kind() == ValueKind::integer) {
            return scalar_constant(form, material_number(evaluator.integer(id)));
        }
        if (evaluator.is_float(id)) {
            return scalar_constant(form, evaluator.float_as_double(id));
        }

        fail(syntax_.span(form), "expected a numeric value or quoted material expression");
        return std::nullopt;
    }

    auto expression(FormId const form) -> std::optional<NodeHandle> {
        if (!syntax_.is_list(form)) {
            if (auto const value{literal_number(syntax_, form)}) {
                return scalar_constant(form, *value);
            }
            if (syntax_.is_bare(form)) {
                auto const found{symbols_.find(syntax_.identifier(form))};
                if (found != symbols_.end()) {
                    return found->second;
                }
                fail(syntax_.token_span(form),
                     std::format("unknown symbol '{}'", syntax_.text(form)));
            } else {
                fail(syntax_.token_span(form), "expected a numeric literal, symbol, or expression");
            }
            return std::nullopt;
        }
        auto const head{syntax_.head(form)};
        if (head.empty()) {
            fail(syntax_.token_span(form), "expression must begin with an operation name");
            return std::nullopt;
        }
        auto const operation{syntax_.head_keyword(form)};
        if (!operation || !lispb::is_material_operator(*operation)) {
            fail(syntax_.token_span(form), std::format("unknown expression form '{}'", head));
            return std::nullopt;
        }
        switch (*operation) {
            case lispb::LanguageKeyword::float2:
                return vector(form, lispb::LanguageKeyword::float2);
            case lispb::LanguageKeyword::float3:
                return vector(form, lispb::LanguageKeyword::float3);
            case lispb::LanguageKeyword::float4:
                return vector(form, lispb::LanguageKeyword::float4);
            case lispb::LanguageKeyword::add:
                return arithmetic(form, NodeKind::add);
            case lispb::LanguageKeyword::subtract:
                return arithmetic(form, NodeKind::subtract);
            case lispb::LanguageKeyword::multiply:
                return arithmetic(form, NodeKind::multiply);
            case lispb::LanguageKeyword::divide:
                return arithmetic(form, NodeKind::divide);
            case lispb::LanguageKeyword::lerp:
                return lerp(form);
            case lispb::LanguageKeyword::saturate:
                return saturate(form);
            case lispb::LanguageKeyword::step:
                return step(form);
            case lispb::LanguageKeyword::time:
                return time(form);
            case lispb::LanguageKeyword::texcoord:
                return texcoord(form);
            case lispb::LanguageKeyword::per_instance_custom_data:
                return per_instance_custom_data(form);
            case lispb::LanguageKeyword::sample:
                return sample(form);
            case lispb::LanguageKeyword::texture:
                return texture(form);
            case lispb::LanguageKeyword::swizzle:
                return swizzle(form);
            case lispb::LanguageKeyword::transform_position:
                return transform_position(form);
            case lispb::LanguageKeyword::scene_texture:
                return scene_texture(form);
            case lispb::LanguageKeyword::shader_call:
                return shader_call(form);
            case lispb::LanguageKeyword::custom:
                return custom(form);
            case lispb::LanguageKeyword::sin:
                return trigonometric(form, NodeKind::sine);
            case lispb::LanguageKeyword::cos:
                return trigonometric(form, NodeKind::cosine);
            case lispb::LanguageKeyword::world_position:
                return standard_value(
                    form, NodeKind::world_position, lispb::LanguageKeyword::float3);
            case lispb::LanguageKeyword::object_position:
                return standard_value(
                    form, NodeKind::object_position, lispb::LanguageKeyword::float3);
            case lispb::LanguageKeyword::pixel_normal:
                return standard_value(form, NodeKind::pixel_normal, lispb::LanguageKeyword::float3);
            case lispb::LanguageKeyword::vertex_normal:
                return standard_value(
                    form, NodeKind::vertex_normal, lispb::LanguageKeyword::float3);
            case lispb::LanguageKeyword::camera_vector:
                return standard_value(
                    form, NodeKind::camera_vector, lispb::LanguageKeyword::float3);
            case lispb::LanguageKeyword::camera_position:
                return standard_value(
                    form, NodeKind::camera_position, lispb::LanguageKeyword::float3);
            case lispb::LanguageKeyword::vertex_color:
                return standard_value(form, NodeKind::vertex_color, lispb::LanguageKeyword::float4);
            default:
                std::unreachable();
        }
    }

    auto vector(FormId const form, lispb::LanguageKeyword const type) -> std::optional<NodeHandle> {
        auto const components{component_count(type)};
        if (syntax_.children(form).size() != components + 1) {
            fail(syntax_.token_span(form), "vector constructor has the wrong arity");
            return std::nullopt;
        }

        std::array<double, 4> values{};
        bool is_constant{true};
        for (std::size_t index{}; index < components; ++index) {
            auto const value{literal_number(syntax_, syntax_.child(form, index + 1))};
            if (!value) {
                is_constant = false;
                break;
            }
            values[index] = *value;
        }
        if (is_constant) {
            return material_.nodes.add_constant(type,
                                                material_span(syntax_.token_span(form)),
                                                {},
                                                std::span{values}.first(components));
        }

        std::array<NodeHandle, 4> inputs;
        std::size_t input_count{};
        for (std::size_t index{}; index < components; ++index) {
            auto const component{expression(syntax_.children(form)[index + 1])};
            if (!component) {
                continue;
            }
            if (material_.nodes.type(*component) != lispb::LanguageKeyword::float_) {
                fail(syntax_.token_span(syntax_.children(form)[index + 1]),
                     "vector constructor components must be scalar values");
                continue;
            }
            inputs[input_count++] = *component;
        }
        if (input_count != components) {
            return std::nullopt;
        }
        return material_.nodes.add(NodeKind::vector_constructor,
                                   type,
                                   material_span(syntax_.token_span(form)),
                                   std::span{inputs}.first(components));
    }

    auto arithmetic(FormId const form, NodeKind const kind) -> std::optional<NodeHandle> {
        auto const is_nary{kind == NodeKind::add || kind == NodeKind::multiply};
        if (syntax_.children(form).size() < 3 || (!is_nary && syntax_.children(form).size() != 3)) {
            fail(syntax_.token_span(form),
                 is_nary ? "addition and multiplication require at least two operands"
                         : "subtraction and division require two operands");
            return std::nullopt;
        }

        std::vector<NodeHandle> inputs;
        inputs.reserve(syntax_.children(form).size() - 1);
        for (std::size_t index{1}; index < syntax_.children(form).size(); ++index) {
            auto const input{expression(syntax_.children(form)[index])};
            if (input) {
                inputs.push_back(*input);
            }
        }
        if (inputs.size() != syntax_.children(form).size() - 1) {
            return std::nullopt;
        }

        auto type{material_.nodes.type(inputs.front())};
        for (std::size_t index{1}; index < inputs.size(); ++index) {
            type = promote_value_types(type, material_.nodes.type(inputs[index]));
        }
        if (!lispb::is_material_value_type(type)) {
            fail(syntax_.token_span(form),
                 "arithmetic operands must be compatible scalar/vector values");
            return std::nullopt;
        }
        return material_.nodes.add(kind, type, material_span(syntax_.token_span(form)), inputs);
    }

    auto time(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 1) {
            fail(syntax_.token_span(form), "time requires no operands");
            return std::nullopt;
        }
        return material_.nodes.add(NodeKind::time,
                                   lispb::LanguageKeyword::float_,
                                   material_span(syntax_.token_span(form)),
                                   {});
    }

    auto trigonometric(FormId const form, NodeKind const kind) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form),
                 std::format("{} requires one operand", syntax_.head(form)));
            return std::nullopt;
        }
        auto const input{expression(syntax_.children(form)[1])};
        if (!input) {
            return std::nullopt;
        }
        if (material_.nodes.type(*input) != lispb::LanguageKeyword::float_) {
            fail(syntax_.token_span(form),
                 std::format("{} requires a scalar operand", syntax_.head(form)));
            return std::nullopt;
        }
        return material_.nodes.add(kind,
                                   lispb::LanguageKeyword::float_,
                                   material_span(syntax_.token_span(form)),
                                   std::array{*input});
    }

    auto lerp(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 4) {
            fail(syntax_.token_span(form), "lerp requires three operands");
            return std::nullopt;
        }
        auto const first{expression(syntax_.children(form)[1])};
        auto const second{expression(syntax_.children(form)[2])};
        auto const alpha{expression(syntax_.children(form)[3])};
        if (!first || !second || !alpha) {
            return std::nullopt;
        }
        auto const type{
            promote_value_types(material_.nodes.type(*first), material_.nodes.type(*second))};
        auto const alpha_type{material_.nodes.type(*alpha)};
        if (type == lispb::LanguageKeyword::invalid ||
            (alpha_type != lispb::LanguageKeyword::float_ && alpha_type != type)) {
            fail(syntax_.token_span(form), "lerp operands are not compatible");
            return std::nullopt;
        }
        return material_.nodes.add(NodeKind::lerp,
                                   type,
                                   material_span(syntax_.token_span(form)),
                                   std::array{*first, *second, *alpha});
    }

    auto saturate(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form), "saturate requires one operand");
            return std::nullopt;
        }
        auto const input{expression(syntax_.children(form)[1])};
        if (!input) {
            return std::nullopt;
        }
        auto const type{material_.nodes.type(*input)};
        if (!lispb::is_material_numeric_type(type)) {
            fail(syntax_.token_span(form), "saturate requires a numeric operand");
            return std::nullopt;
        }
        return material_.nodes.add(
            NodeKind::saturate, type, material_span(syntax_.token_span(form)), std::array{*input});
    }

    auto step(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 3) {
            fail(syntax_.token_span(form), "step requires an edge and value");
            return std::nullopt;
        }
        auto const edge{expression(syntax_.children(form)[1])};
        auto const value{expression(syntax_.children(form)[2])};
        if (!edge || !value) {
            return std::nullopt;
        }
        if (material_.nodes.type(*edge) != lispb::LanguageKeyword::float_ ||
            material_.nodes.type(*value) != lispb::LanguageKeyword::float_) {
            fail(syntax_.token_span(form), "step requires scalar operands");
            return std::nullopt;
        }
        return material_.nodes.add(NodeKind::step,
                                   lispb::LanguageKeyword::float_,
                                   material_span(syntax_.token_span(form)),
                                   std::array{*edge, *value});
    }

    auto texcoord(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form), "texcoord requires one index");
            return std::nullopt;
        }
        auto const value{evaluated_index(syntax_, syntax_.children(form)[1])};
        if (!value || *value > 7) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "texture-coordinate index must be an integer from 0 to 7");
            return std::nullopt;
        }
        return material_.nodes.add_texture_coordinate(lispb::LanguageKeyword::float2,
                                                      material_span(syntax_.token_span(form)),
                                                      {},
                                                      static_cast<unsigned>(*value));
    }

    auto sample(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 3) {
            fail(syntax_.token_span(form), "sample requires a texture and float2 coordinates");
            return std::nullopt;
        }
        auto const texture{expression(syntax_.children(form)[1])};
        auto const coordinates{expression(syntax_.children(form)[2])};
        if (!texture || !coordinates) {
            return std::nullopt;
        }
        if (material_.nodes.type(*texture) != lispb::LanguageKeyword::texture ||
            material_.nodes.type(*coordinates) != lispb::LanguageKeyword::float2) {
            fail(syntax_.token_span(form), "sample requires arguments (texture, float2)");
            return std::nullopt;
        }
        return material_.nodes.add_sample(lispb::LanguageKeyword::float4,
                                          material_span(syntax_.token_span(form)),
                                          std::array{*texture, *coordinates},
                                          material_.nodes.texture_sampler_type(*texture));
    }

    auto resolve_texture(FormId const path_form) -> std::optional<lispb::StringId> {
        if (syntax_.kind(path_form) != TokenKind::string) {
            fail(syntax_.token_span(path_form), "texture path must be quoted");
            return std::nullopt;
        }
        auto resolved{resolver_.resolve == nullptr
                          ? std::nullopt
                          : resolver_.resolve(resolver_.ctx, syntax_.text(path_form))};
        if (!resolved) {
            fail(syntax_.token_span(path_form),
                 std::format("unresolved texture asset '{}'", syntax_.text(path_form)));
            return std::nullopt;
        }
        auto const path{material_.intern(*resolved)};
        if (std::ranges::find(material_.texture_dependencies, path) ==
            material_.texture_dependencies.end()) {
            material_.texture_dependencies.push_back(path);
        }
        return path;
    }

    auto texture(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form), "texture requires one quoted asset path");
            return std::nullopt;
        }
        auto texture_path{resolve_texture(syntax_.children(form)[1])};
        if (!texture_path) {
            return std::nullopt;
        }
        return material_.nodes.add_texture_object(lispb::LanguageKeyword::texture,
                                                  material_span(syntax_.token_span(form)),
                                                  {},
                                                  *texture_path,
                                                  lispb::LanguageKeyword::linear_color);
    }

    auto swizzle(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 3) {
            fail(syntax_.token_span(form), "swizzle requires an expression and component mask");
            return std::nullopt;
        }
        auto const input{expression(syntax_.children(form)[1])};
        auto const mask{atom(syntax_.children(form)[2], "component mask")};
        if (!input || !mask) {
            return std::nullopt;
        }
        auto const input_components{component_count(material_.nodes.type(*input))};
        auto const valid_mask{!mask->empty() && mask->size() <= 4 &&
                              std::ranges::all_of(*mask, [](char const component) {
                                  return component == 'r' || component == 'g' || component == 'b' ||
                                         component == 'a';
                              })};
        std::size_t previous_component{};
        bool ordered{true};
        for (std::size_t index{}; valid_mask && index < mask->size(); ++index) {
            auto const component{std::string_view{"rgba"}.find((*mask)[index])};
            if (component >= input_components || (index != 0 && component <= previous_component)) {
                ordered = false;
                break;
            }
            previous_component = component;
        }
        if (!valid_mask || !ordered) {
            fail(syntax_.token_span(syntax_.children(form)[2]),
                 "component mask must select ordered, unique components present in the input");
            return std::nullopt;
        }
        static constexpr std::array result_types{lispb::LanguageKeyword::float_,
                                                 lispb::LanguageKeyword::float2,
                                                 lispb::LanguageKeyword::float3,
                                                 lispb::LanguageKeyword::float4};
        auto const result_type{result_types[mask->size() - 1]};
        return material_.nodes.add_component_mask(result_type,
                                                  material_span(syntax_.token_span(form)),
                                                  std::array{*input},
                                                  syntax_.identifier(syntax_.children(form)[2]));
    }

    auto standard_value(FormId const form, NodeKind const kind, lispb::LanguageKeyword const type)
        -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 1) {
            fail(syntax_.token_span(form), "standard material value requires no operands");
            return std::nullopt;
        }
        return material_.nodes.add(kind, type, material_span(syntax_.token_span(form)), {});
    }

    auto transform_position(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 4) {
            fail(syntax_.token_span(form),
                 "transform-position requires source space, destination space, and value");
            return std::nullopt;
        }
        auto const source{atom(syntax_.children(form)[1], "source position space")};
        auto const destination{atom(syntax_.children(form)[2], "destination position space")};
        if (!source || !destination) {
            return std::nullopt;
        }
        auto const source_space{syntax_.keyword(syntax_.child(form, 1))};
        auto const destination_space{syntax_.keyword(syntax_.child(form, 2))};
        if (!source_space || !destination_space ||
            !lispb::is_material_position_space(*source_space) ||
            !lispb::is_material_position_space(*destination_space) ||
            *source_space == *destination_space) {
            fail(syntax_.token_span(form),
                 "transform-position requires two distinct supported spaces");
            return std::nullopt;
        }
        auto const input{expression(syntax_.children(form)[3])};
        if (!input) {
            return std::nullopt;
        }
        if (material_.nodes.type(*input) != lispb::LanguageKeyword::float3) {
            fail(syntax_.token_span(syntax_.children(form)[3]),
                 "transform-position value must be float3");
            return std::nullopt;
        }
        return material_.nodes.add_transform_position(lispb::LanguageKeyword::float3,
                                                      material_span(syntax_.token_span(form)),
                                                      std::array{*input},
                                                      *source_space,
                                                      *destination_space);
    }

    auto scene_texture(FormId const form) -> std::optional<NodeHandle> {
        auto const name{setting_value(form, "scene-texture")};
        if (!name) {
            return std::nullopt;
        }
        auto const texture{syntax_.keyword(syntax_.child(form, 1))};
        if (texture == lispb::LanguageKeyword::post_process_input0) {
            return material_.nodes.add_scene_texture(lispb::LanguageKeyword::float4,
                                                     material_span(syntax_.token_span(form)),
                                                     {},
                                                     lispb::LanguageKeyword::post_process_input0);
        }
        if (texture == lispb::LanguageKeyword::scene_depth) {
            return material_.nodes.add_scene_texture(lispb::LanguageKeyword::float_,
                                                     material_span(syntax_.token_span(form)),
                                                     {},
                                                     lispb::LanguageKeyword::scene_depth);
        }
        fail(syntax_.token_span(syntax_.children(form)[1]),
             std::format("unsupported scene texture '{}'", *name));
        return std::nullopt;
    }

    struct TypedInputs {
        std::vector<NodeHandle> nodes;
        std::vector<CustomInputId> declarations;
    };

    auto typed_inputs(FormId list, NodeKind kind) -> TypedInputs {
        auto const shader{kind == NodeKind::shader_call};
        auto const label{shader ? "shader-call" : "custom"};
        auto const count{syntax_.children(list).size()};
        TypedInputs result;
        result.nodes.reserve(count);
        result.declarations.reserve(count);
        std::set<lispb::StringId> names;
        for (std::size_t i{}; i < count; ++i) {
            auto const declaration{syntax_.child(list, i)};
            if (!syntax_.is_list(declaration) || syntax_.children(declaration).size() != 3) {
                fail(syntax_.token_span(declaration),
                     std::format("{} input must be (name type expression)", label));
                continue;
            }

            auto const fields{syntax_.children(declaration)};
            auto const name{
                atom(fields[0], shader ? "shader-call input name" : "custom input name")};
            auto const type_name{
                atom(fields[1], shader ? "shader-call input type" : "custom input type")};
            auto const type{
                type_name ? syntax_.keyword(fields[1]).value_or(lispb::LanguageKeyword::invalid)
                          : lispb::LanguageKeyword::invalid};
            if (!name || !syntax_.spelling(fields[0]).identifier() ||
                !lispb::is_material_value_type(type)) {
                fail(syntax_.token_span(declaration),
                     shader ? "invalid or duplicate shader-call input declaration"
                            : "invalid custom input declaration");
                continue;
            }

            auto const name_id{syntax_.identifier(fields[0])};
            if (!names.insert(name_id).second) {
                if (shader) {
                    fail(syntax_.token_span(declaration),
                         "invalid or duplicate shader-call input declaration");
                } else {
                    fail(syntax_.token_span(fields[0]),
                         std::format("duplicate custom input '{}'", *name));
                }
                continue;
            }

            auto const input{expression(fields[2])};
            if (!input) {
                continue;
            }
            if (material_.nodes.type(*input) != type) {
                fail(syntax_.token_span(declaration),
                     std::format("{} input expression does not match its declared type", label));
                continue;
            }

            result.nodes.push_back(*input);
            result.declarations.push_back(material_.nodes.input_declarations.append(name_id, type));
        }
        return result;
    }

    auto shader_call(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 5) {
            fail(syntax_.token_span(form),
                 "shader-call requires result type, include path, function, and input list");
            return std::nullopt;
        }
        auto const result_name{atom(syntax_.children(form)[1], "shader-call result type")};
        auto const result_type{
            result_name
                ? syntax_.keyword(syntax_.child(form, 1)).value_or(lispb::LanguageKeyword::invalid)
                : lispb::LanguageKeyword::invalid};
        auto const function{atom(syntax_.children(form)[3], "shader function")};
        auto const path_form{syntax_.children(form)[2]};
        auto const decls{syntax_.children(form)[4]};
        if (!lispb::is_material_numeric_type(result_type)) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "shader-call result type must be float, float2, float3, or float4");
            return std::nullopt;
        }
        if (syntax_.kind(path_form) != TokenKind::string || syntax_.text(path_form).empty() ||
            syntax_.text(path_form).front() != '/' ||
            !(syntax_.text(path_form).ends_with(".ush") ||
              syntax_.text(path_form).ends_with(".usf"))) {
            fail(syntax_.token_span(path_form),
                 "shader-call requires an absolute virtual .ush or .usf path");
            return std::nullopt;
        }
        if (!function || !syntax_.spelling(syntax_.child(form, 3)).identifier()) {
            fail(syntax_.token_span(syntax_.children(form)[3]), "invalid shader function name");
            return std::nullopt;
        }
        if (!syntax_.is_list(decls)) {
            fail(syntax_.token_span(decls), "shader-call inputs must be a list");
            return std::nullopt;
        }

        auto const inputs{typed_inputs(decls, NodeKind::shader_call)};
        if (inputs.nodes.size() != syntax_.children(decls).size()) {
            return std::nullopt;
        }
        return material_.nodes.add_shader_call(result_type,
                                               material_span(syntax_.token_span(form)),
                                               inputs.nodes,
                                               syntax_.text_id(path_form),
                                               syntax_.identifier(syntax_.children(form)[3]),
                                               inputs.declarations);
    }

    auto per_instance_custom_data(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form), "per-instance-custom-data requires one index");
            return std::nullopt;
        }
        auto const value{evaluated_index(syntax_, syntax_.children(form)[1])};
        if (!value || *value > std::numeric_limits<std::int32_t>::max()) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "per-instance custom-data index must be a non-negative integer");
            return std::nullopt;
        }
        return material_.nodes.add_per_instance_custom_data(lispb::LanguageKeyword::float_,
                                                            material_span(syntax_.token_span(form)),
                                                            {},
                                                            static_cast<unsigned>(*value));
    }

    auto custom(FormId const form) -> std::optional<NodeHandle> {
        if (syntax_.children(form).size() < 4) {
            fail(syntax_.token_span(form), "custom requires a result type, input list, and HLSL");
            return std::nullopt;
        }
        auto const result_name{atom(syntax_.children(form)[1], "custom result type")};
        auto const result_type{
            result_name
                ? syntax_.keyword(syntax_.child(form, 1)).value_or(lispb::LanguageKeyword::invalid)
                : lispb::LanguageKeyword::invalid};
        if (!lispb::is_material_numeric_type(result_type)) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "custom result type must be float, float2, float3, or float4");
            return std::nullopt;
        }
        auto const decls{syntax_.children(form)[2]};
        if (!syntax_.is_list(decls)) {
            fail(syntax_.token_span(decls), "custom inputs must be a list");
            return std::nullopt;
        }
        auto const inputs{typed_inputs(decls, NodeKind::custom)};
        lispb::StringId description;

        std::size_t index{3};
        if (index < syntax_.children(form).size() &&
            syntax_.kind(syntax_.children(form)[index]) == TokenKind::attribute) {
            if (syntax_.keyword(syntax_.children(form)[index]) !=
                    lispb::LanguageKeyword::description ||
                index + 1 >= syntax_.children(form).size() ||
                syntax_.kind(syntax_.children(form)[index + 1]) != TokenKind::string) {
                fail(syntax_.token_span(syntax_.children(form)[index]),
                     "custom supports only :description followed by a string");
                return std::nullopt;
            }
            description = syntax_.text_id(syntax_.children(form)[index + 1]);
            index += 2;
        }
        std::string code;
        for (; index < syntax_.children(form).size(); ++index) {
            if (syntax_.kind(syntax_.children(form)[index]) != TokenKind::string) {
                fail(syntax_.token_span(syntax_.children(form)[index]),
                     "custom HLSL must be one or more strings");
                return std::nullopt;
            }
            code += syntax_.text(syntax_.children(form)[index]);
        }
        if (code.empty()) {
            fail(syntax_.token_span(form), "custom HLSL must not be empty");
            return std::nullopt;
        }
        return material_.nodes.add_custom(result_type,
                                          material_span(syntax_.token_span(form)),
                                          inputs.nodes,
                                          description,
                                          material_.strings->intern(code),
                                          inputs.declarations);
    }

    lispb::Syntax& syntax_;
    lispb::SourceFileId source_;
    TextureResolver resolver_;
    MaterialIR& material_;
    std::unordered_map<lispb::StringId, NodeHandle> symbols_;
    std::size_t diagnostic_begin_;
    std::vector<lispb::StringId> span_paths_;
};

}

auto analyze_declaration(lispb::Syntax& syntax,
                         lispb::SourceFileId source,
                         lispb::FormId declaration,
                         TextureResolver resolver,
                         MaterialIR& material) -> std::vector<Diagnostic> {
    return Analyzer{syntax, source, resolver, material}.analyze_declaration(declaration);
}

}
