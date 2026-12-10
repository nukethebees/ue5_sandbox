#include <material_gen/MaterialFrontend.h>

#include "material_type_rules.h"

#include <codegen/sexpr/evaluator.h>
#include <codegen/sexpr/indices.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_error.h>
#include <codegen/sexpr/source_span.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <codegen/sexpr/token_kind.h>
#include <lispb/diagnostic_severity.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/project_loader.h>
#include <lispb/strings.h>
#include <material_gen/BlendMode.h>
#include <material_gen/CustomInputs.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/Indices.h>
#include <material_gen/MaterialClause.h>
#include <material_gen/MaterialDomain.h>
#include <material_gen/MaterialIR.h>
#include <material_gen/MaterialOperator.h>
#include <material_gen/NamedNodes.h>
#include <material_gen/NodeKind.h>
#include <material_gen/Nodes.h>
#include <material_gen/Parameters.h>
#include <material_gen/PositionSpace.h>
#include <material_gen/SceneTexture.h>
#include <material_gen/ShadingModel.h>
#include <material_gen/SourceSpan.h>
#include <material_gen/TextureResolver.h>
#include <material_gen/TextureSamplerType.h>
#include <material_gen/ValueType.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <charconv>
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
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace material_synth {
namespace {

using lispb::codegen::sexpr::FormId;
using ParserSourceSpan = lispb::codegen::sexpr::SourceSpan;
using lispb::codegen::sexpr::TokenKind;

auto evaluated_index(lispb::codegen::sexpr::Syntax& syntax, FormId form)
    -> std::optional<std::uint64_t> {
    auto& evaluator{syntax.evaluator()};
    auto const id{evaluator.evaluate(form)};
    if (evaluator.kind(id) != lispb::codegen::sexpr::ValueKind::integer) {
        return std::nullopt;
    }
    auto const value{evaluator.integer(id)};
    if (value.negative) {
        return std::nullopt;
    }
    return value.magnitude;
}

auto evaluated_number(lispb::codegen::sexpr::Syntax& syntax, FormId form) -> std::optional<double> {
    auto& evaluator{syntax.evaluator()};
    auto const id{evaluator.evaluate(form)};
    if (!evaluator.is_floating(id)) {
        return std::nullopt;
    }
    return evaluator.floating(id);
}
auto parse_number(lispb::codegen::sexpr::Syntax& syntax, FormId form) -> std::optional<double> {
    auto& evaluator{syntax.evaluator()};
    if (auto const value{evaluator.embedded_value(form)}) {
        using lispb::codegen::sexpr::ValueKind;
        if (evaluator.is_floating(*value)) {
            return evaluator.floating(*value);
        }
        if (evaluator.kind(*value) == ValueKind::integer) {
            auto const integer{evaluator.integer(*value)};
            auto const magnitude{static_cast<double>(integer.magnitude)};
            return integer.negative ? -magnitude : magnitude;
        }
        return std::nullopt;
    }
    if (syntax.kind(form) != TokenKind::atom) {
        return std::nullopt;
    }
    auto const text{syntax.text(form)};
    if (!text.empty() && text.ends_with('f') && text.contains('.') &&
        (text.front() == '+' || text.front() == '-' || text.front() == '.' ||
         (text.front() >= '0' && text.front() <= '9'))) {
        return evaluator.single(evaluator.evaluate(form));
    }
    double value{};
    auto const* const begin{syntax.text(form).data()};
    auto const* const end{begin + syntax.text(form).size()};
    auto const [position, error]{std::from_chars(begin, end, value)};
    if (error != std::errc{} || position != end || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

auto parse_type(std::string_view const name) -> ValueType {
    if (name == "float") {
        return ValueType::float1;
    }
    if (name == "float2") {
        return ValueType::float2;
    }
    if (name == "float3") {
        return ValueType::float3;
    }
    if (name == "float4") {
        return ValueType::float4;
    }
    if (name == "texture") {
        return ValueType::texture;
    }
    return ValueType::invalid;
}

class Analyzer {
  public:
    Analyzer(lispb::codegen::sexpr::Syntax& syntax,
             lispb::codegen::sexpr::SourceFileId const source,
             TextureResolver const resolver,
             MaterialIR& material)
        : syntax_{syntax}
        , source_{source}
        , resolver_{resolver}
        , material_{material}
        , diagnostic_begin_{syntax.sources().diagnostics().size()} {
        assert(material.strings == &syntax.strings());
    }

    auto run() -> std::vector<Diagnostic> {
        lispb::codegen::sexpr::HandleRange forms;
        try {
            forms = lispb::codegen::sexpr::expand_source(syntax_, source_);
        } catch (lispb::codegen::sexpr::SourceError const&) {
            return collect_diagnostics();
        } catch (std::exception const& error) {
            fail({.file = source_}, error.what());
            return collect_diagnostics();
        }

        if (forms.count != 1 || syntax_.head(syntax_.forms(forms).front()) != "material") {
            fail((forms.count == 0) ? ParserSourceSpan{.file = source_}
                                    : syntax_.token_span(syntax_.forms(forms).front()),
                 "source must contain exactly one material definition");
            return collect_diagnostics();
        }
        return analyze_declaration(syntax_.forms(forms).front());
    }

    auto analyze_declaration(lispb::codegen::sexpr::FormId declaration) -> std::vector<Diagnostic> {
        try {
            parse_material(declaration);
        } catch (lispb::codegen::sexpr::SourceError const&) {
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
        if (syntax_.is_list(form) || syntax_.kind(form) != TokenKind::atom) {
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
        if (!name || !valid_identifier(*name)) {
            if (name) {
                fail(syntax_.token_span(syntax_.children(form)[1]), "invalid material identifier");
            }
            return;
        }
        material_.settings.name = syntax_.identifier(syntax_.children(form)[1]);

        std::vector<MaterialClause> clauses;
        clauses.reserve(material_clause_singleton_values.size());
        auto const count{syntax_.children(form).size()};
        for (std::size_t index{2}; index < count; ++index) {
            auto const clause{syntax_.children(form)[index]};
            auto const head{syntax_.head(clause)};
            if (head.empty()) {
                fail(syntax_.token_span(clause),
                     "material clause must be a list beginning with a symbol");
                continue;
            }
            auto const kind{try_parse_serialized_material_clause(head)};
            if (!kind) {
                fail(syntax_.token_span(clause), std::format("unknown material clause '{}'", head));
                continue;
            }
            if (is_singleton(*kind)) {
                if (std::ranges::contains(clauses, *kind)) {
                    fail(syntax_.token_span(clause),
                         std::format("duplicate material setting '{}'", head));
                    continue;
                }
                clauses.push_back(*kind);
            }
            switch (*kind) {
                case MaterialClause::asset:
                    parse_asset(clause);
                    break;
                case MaterialClause::domain:
                    parse_domain(clause);
                    break;
                case MaterialClause::blend:
                    parse_blend_mode(clause);
                    break;
                case MaterialClause::shading:
                    parse_shading_model(clause);
                    break;
                case MaterialClause::two_sided:
                    material_.settings.flags.set_two_sided(parse_boolean_setting(clause, head));
                    break;
                case MaterialClause::disable_depth_test:
                    material_.settings.flags.set_disable_depth_test(
                        parse_boolean_setting(clause, head));
                    break;
                case MaterialClause::usage:
                    parse_usage(clause);
                    break;
                case MaterialClause::adopt_existing:
                    material_.settings.flags.set_adopt_existing(
                        parse_boolean_setting(clause, head));
                    break;
                case MaterialClause::opacity_mask_clip:
                    parse_opacity_mask_clip(clause);
                    break;
                case MaterialClause::parameter:
                    parse_parameter(clause);
                    break;
                case MaterialClause::let_:
                    parse_binding(clause);
                    break;
                default:
                    assert(is_output(*kind));
                    parse_output(clause, head);
                    break;
            }
        }
        for (auto const required : material_clause_required_values) {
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
        if (auto const parsed{try_parse_serialized_material_domain(*value)}) {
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
        if (auto const parsed{try_parse_serialized_blend_mode(*value)}) {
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
        if (auto const parsed{try_parse_serialized_shading_model(*value)}) {
            material_.settings.shading_model = *parsed;
        } else {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("unknown shading model '{}'", *value));
        }
    }

    auto parse_boolean_setting(FormId const form, std::string_view const name) -> bool {
        auto const value{setting_value(form, name)};
        if (!value) {
            return false;
        }
        if (*value == "true") {
            return true;
        }
        if (*value != "false") {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("{} requires 'true' or 'false'", name));
        }
        return false;
    }

    void parse_usage(FormId const form) {
        auto const value{setting_value(form, "usage")};
        if (!value) {
            return;
        }
        if (*value == "instanced-static-meshes") {
            material_.settings.flags.set_used_with_instanced_static_meshes(true);
        } else if (*value == "particle-sprites") {
            material_.settings.flags.set_used_with_particle_sprites(true);
        } else {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("unknown material usage '{}'", *value));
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
        if (!type_name || !name || !valid_identifier(*name)) {
            if (name && !valid_identifier(*name)) {
                fail(syntax_.token_span(syntax_.children(form)[2]), "invalid parameter identifier");
            }
            return;
        }
        ValueType const type{*type_name == "scalar"    ? ValueType::float1
                             : *type_name == "color"   ? ValueType::float4
                             : *type_name == "texture" ? ValueType::texture
                                                       : ValueType::invalid};
        if (type == ValueType::invalid) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 std::format("unknown parameter type '{}'", *type_name));
            return;
        }
        if (symbols_.contains(syntax_.identifier(syntax_.children(form)[2]))) {
            fail(syntax_.token_span(syntax_.children(form)[2]),
                 std::format("duplicate parameter or binding '{}'", *name));
            return;
        }
        auto const valid_size{type == ValueType::float4    ? syntax_.children(form).size() == 7
                              : type == ValueType::texture ? syntax_.children(form).size() == 4 ||
                                                                 syntax_.children(form).size() == 6
                                                           : syntax_.children(form).size() == 4};
        if (!valid_size) {
            fail(syntax_.token_span(form), "parameter default has the wrong arity");
            return;
        }

        std::array<double, 4> parameter_defaults{};
        lispb::StringId parameter_texture;
        auto parameter_sampler{TextureSamplerType::linear_color};
        if (type == ValueType::texture) {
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
                if (syntax_.kind(syntax_.children(form)[4]) != TokenKind::keyword ||
                    syntax_.text(syntax_.children(form)[4]) != "sampler") {
                    fail(syntax_.token_span(syntax_.children(form)[4]),
                         "texture parameter supports only the :sampler option");
                    return;
                }
                auto const sampler{atom(syntax_.children(form)[5], "texture sampler")};
                if (!sampler) {
                    return;
                }
                auto const parsed{try_parse_serialized_texture_sampler_type(*sampler)};
                if (!parsed) {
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
        if (!name || !valid_identifier(*name)) {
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

    void parse_output(FormId const form, std::string_view const name) {
        if (syntax_.children(form).size() != 2) {
            fail(syntax_.token_span(form), std::format("{} requires one expression", name));
            return;
        }
        if (std::ranges::any_of(material_.outputs.handles(), [&](NamedNodeId output) {
                return material_.text(material_.outputs.name[output.value]) == name;
            })) {
            fail(syntax_.token_span(form), std::format("duplicate {} output", name));
            return;
        }
        auto const node{evaluated_expression(syntax_.child(form, 1))};
        if (node) {
            material_.outputs.append(syntax_.identifier(syntax_.child(form, 0)),
                                     *node,
                                     material_span(syntax_.token_span(form)));
        }
    }

    auto evaluated_expression(FormId form) -> std::optional<NodeHandle> {
        auto& evaluator{syntax_.evaluator()};
        auto const id{evaluator.evaluate(form)};
        using lispb::codegen::sexpr::ValueKind;
        switch (evaluator.kind(id)) {
            case ValueKind::syntax:
                return expression(evaluator.quoted(id));
            case ValueKind::integer: {
                auto const number{evaluator.integer(id)};
                auto const magnitude{static_cast<double>(number.magnitude)};
                return material_.nodes.add_constant(
                    ValueType::float1,
                    material_span(syntax_.span(form)),
                    {},
                    std::array{number.negative ? -magnitude : magnitude});
            }
            case ValueKind::single:
            case ValueKind::floating:
                return material_.nodes.add_constant(ValueType::float1,
                                                    material_span(syntax_.span(form)),
                                                    {},
                                                    std::array{evaluator.floating(id)});
            case ValueKind::boolean:
            case ValueKind::string:
                fail(syntax_.span(form), "expected a numeric value or quoted material expression");
                return std::nullopt;
        }
        std::unreachable();
    }

    auto expression(FormId const form) -> std::optional<NodeHandle> {
        if (!syntax_.is_list(form)) {
            if (auto const value{parse_number(syntax_, form)}) {
                return material_.nodes.add_constant(ValueType::float1,
                                                    material_span(syntax_.token_span(form)),
                                                    {},
                                                    std::array{*value});
            }
            if (syntax_.kind(form) == TokenKind::atom) {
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
        auto const operation{try_parse_serialized_material_operator(head)};
        if (!operation) {
            fail(syntax_.token_span(form), std::format("unknown expression form '{}'", head));
            return std::nullopt;
        }
        switch (*operation) {
            case MaterialOperator::float2:
                return vector(form, ValueType::float2);
            case MaterialOperator::float3:
                return vector(form, ValueType::float3);
            case MaterialOperator::float4:
                return vector(form, ValueType::float4);
            case MaterialOperator::add:
                return arithmetic(form, NodeKind::add);
            case MaterialOperator::subtract:
                return arithmetic(form, NodeKind::subtract);
            case MaterialOperator::multiply:
                return arithmetic(form, NodeKind::multiply);
            case MaterialOperator::divide:
                return arithmetic(form, NodeKind::divide);
            case MaterialOperator::lerp:
                return lerp(form);
            case MaterialOperator::saturate:
                return saturate(form);
            case MaterialOperator::step:
                return step(form);
            case MaterialOperator::time:
                return time(form);
            case MaterialOperator::texcoord:
                return texcoord(form);
            case MaterialOperator::per_instance_custom_data:
                return per_instance_custom_data(form);
            case MaterialOperator::sample:
                return sample(form);
            case MaterialOperator::texture:
                return texture(form);
            case MaterialOperator::swizzle:
                return swizzle(form);
            case MaterialOperator::transform_position:
                return transform_position(form);
            case MaterialOperator::scene_texture:
                return scene_texture(form);
            case MaterialOperator::shader_call:
                return shader_call(form);
            case MaterialOperator::custom:
                return custom(form);
            case MaterialOperator::sin:
                return trigonometric(form, NodeKind::sine);
            case MaterialOperator::cos:
                return trigonometric(form, NodeKind::cosine);
            case MaterialOperator::world_position:
                return standard_value(form, NodeKind::world_position, ValueType::float3);
            case MaterialOperator::object_position:
                return standard_value(form, NodeKind::object_position, ValueType::float3);
            case MaterialOperator::pixel_normal:
                return standard_value(form, NodeKind::pixel_normal, ValueType::float3);
            case MaterialOperator::vertex_normal:
                return standard_value(form, NodeKind::vertex_normal, ValueType::float3);
            case MaterialOperator::camera_vector:
                return standard_value(form, NodeKind::camera_vector, ValueType::float3);
            case MaterialOperator::camera_position:
                return standard_value(form, NodeKind::camera_position, ValueType::float3);
            case MaterialOperator::vertex_color:
                return standard_value(form, NodeKind::vertex_color, ValueType::float4);
        }
        std::unreachable();
    }

    auto vector(FormId const form, ValueType const type) -> std::optional<NodeHandle> {
        auto const components{component_count(type)};
        if (syntax_.children(form).size() != components + 1) {
            fail(syntax_.token_span(form), "vector constructor has the wrong arity");
            return std::nullopt;
        }

        std::array<double, 4> values{};
        bool is_constant{true};
        for (std::size_t index{}; index < components; ++index) {
            if (syntax_.is_list(syntax_.child(form, index + 1))) {
                is_constant = false;
                break;
            }
            auto const value{parse_number(syntax_, syntax_.children(form)[index + 1])};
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
            if (material_.nodes.type(*component) != ValueType::float1) {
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
        if (type == ValueType::invalid) {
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
        return material_.nodes.add(
            NodeKind::time, ValueType::float1, material_span(syntax_.token_span(form)), {});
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
        if (material_.nodes.type(*input) != ValueType::float1) {
            fail(syntax_.token_span(form),
                 std::format("{} requires a scalar operand", syntax_.head(form)));
            return std::nullopt;
        }
        return material_.nodes.add(
            kind, ValueType::float1, material_span(syntax_.token_span(form)), std::array{*input});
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
        if (type == ValueType::invalid || (alpha_type != ValueType::float1 && alpha_type != type)) {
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
        if (!is_numeric(type)) {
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
        if (material_.nodes.type(*edge) != ValueType::float1 ||
            material_.nodes.type(*value) != ValueType::float1) {
            fail(syntax_.token_span(form), "step requires scalar operands");
            return std::nullopt;
        }
        return material_.nodes.add(NodeKind::step,
                                   ValueType::float1,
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
        return material_.nodes.add_texture_coordinate(ValueType::float2,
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
        if (material_.nodes.type(*texture) != ValueType::texture ||
            material_.nodes.type(*coordinates) != ValueType::float2) {
            fail(syntax_.token_span(form), "sample requires arguments (texture, float2)");
            return std::nullopt;
        }
        return material_.nodes.add_sample(ValueType::float4,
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
        return material_.nodes.add_texture_object(ValueType::texture,
                                                  material_span(syntax_.token_span(form)),
                                                  {},
                                                  *texture_path,
                                                  TextureSamplerType::linear_color);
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
        auto const result_type{static_cast<ValueType>(static_cast<unsigned>(ValueType::float1) +
                                                      static_cast<unsigned>(mask->size() - 1))};
        return material_.nodes.add_component_mask(result_type,
                                                  material_span(syntax_.token_span(form)),
                                                  std::array{*input},
                                                  syntax_.identifier(syntax_.children(form)[2]));
    }

    auto standard_value(FormId const form, NodeKind const kind, ValueType const type)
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
        auto const source_space{try_parse_serialized_position_space(*source)};
        auto const destination_space{try_parse_serialized_position_space(*destination)};
        if (!source_space || !destination_space || *source_space == *destination_space) {
            fail(syntax_.token_span(form),
                 "transform-position requires two distinct supported spaces");
            return std::nullopt;
        }
        auto const input{expression(syntax_.children(form)[3])};
        if (!input) {
            return std::nullopt;
        }
        if (material_.nodes.type(*input) != ValueType::float3) {
            fail(syntax_.token_span(syntax_.children(form)[3]),
                 "transform-position value must be float3");
            return std::nullopt;
        }
        return material_.nodes.add_transform_position(ValueType::float3,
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
        auto const texture{try_parse_serialized_scene_texture(*name)};
        if (texture == SceneTexture::post_process_input0) {
            return material_.nodes.add_scene_texture(ValueType::float4,
                                                     material_span(syntax_.token_span(form)),
                                                     {},
                                                     SceneTexture::post_process_input0);
        }
        if (texture == SceneTexture::scene_depth) {
            return material_.nodes.add_scene_texture(ValueType::float1,
                                                     material_span(syntax_.token_span(form)),
                                                     {},
                                                     SceneTexture::scene_depth);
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
            auto const type{type_name ? parse_type(*type_name) : ValueType::invalid};
            if (!name || !valid_identifier(*name) || type == ValueType::invalid) {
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
        auto const result_type{result_name ? parse_type(*result_name) : ValueType::invalid};
        auto const function{atom(syntax_.children(form)[3], "shader function")};
        auto const path_form{syntax_.children(form)[2]};
        auto const decls{syntax_.children(form)[4]};
        if (!is_numeric(result_type)) {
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
        if (!function || !valid_identifier(*function)) {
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
        return material_.nodes.add_per_instance_custom_data(ValueType::float1,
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
        auto const result_type{result_name ? parse_type(*result_name) : ValueType::invalid};
        if (!is_numeric(result_type)) {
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
            syntax_.kind(syntax_.children(form)[index]) == TokenKind::keyword) {
            if (syntax_.text(syntax_.children(form)[index]) != "description" ||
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

    lispb::codegen::sexpr::Syntax& syntax_;
    lispb::codegen::sexpr::SourceFileId source_;
    TextureResolver resolver_;
    MaterialIR& material_;
    std::unordered_map<lispb::StringId, NodeHandle> symbols_;
    std::size_t diagnostic_begin_;
    std::vector<lispb::StringId> span_paths_;
};

}

auto analyze(lispb::codegen::sexpr::Syntax& syntax,
             lispb::codegen::sexpr::SourceFileId const source,
             TextureResolver const texture_resolver,
             MaterialIR& material) -> std::vector<Diagnostic> {
    return Analyzer{syntax, source, texture_resolver, material}.run();
}

auto analyze_declaration(lispb::codegen::sexpr::Syntax& syntax,
                         lispb::codegen::sexpr::SourceFileId source,
                         lispb::codegen::sexpr::FormId declaration,
                         TextureResolver resolver,
                         MaterialIR& material) -> std::vector<Diagnostic> {
    return Analyzer{syntax, source, resolver, material}.analyze_declaration(declaration);
}

}
