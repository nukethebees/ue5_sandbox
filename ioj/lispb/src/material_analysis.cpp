#include <lispb/material_analysis.h>

#include <lispb/diagnostic_severity.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/token_kind.h>
#include <lispb/value_id.h>
#include <lispb/word_spelling.h>
#include <material_gen/CustomInputs.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/Indices.h>
#include <material_gen/material_type_rules.h>
#include <material_gen/MaterialFlags.h>
#include <material_gen/MaterialIR.h>
#include <material_gen/MaterialSettings.h>
#include <material_gen/NodeKind.h>
#include <material_gen/Nodes.h>
#include <material_gen/OutputNodes.h>
#include <material_gen/Parameters.h>
#include <material_gen/SourceSpan.h>
#include <material_gen/TextureResolver.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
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

template <typename T>
using ParseResult = std::expected<T, lispb::DiagnosticId>;

using lispb::FormId;
using lispb::LanguageKeyword;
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
        , material_{material} {
        assert(material.strings == &syntax.strings());
    }

    auto analyze_declaration(FormId declaration) -> std::expected<void, Diagnostic> {
        try {
            if (auto const parsed{parse_material(declaration)}; !parsed) {
                return diagnostic(parsed.error());
            }
        } catch (lispb::SourceError const& error) {
            return diagnostic(error.diagnostic());
        }
        return validate(material_);
    }

  private:
    auto diagnostic(lispb::DiagnosticId id) const -> std::unexpected<Diagnostic> {
        auto const& diagnostics{syntax_.sources().diagnostics()};
        auto const location{syntax_.sources().location(diagnostics.span(id))};
        return std::unexpected{Diagnostic{std::string{location.path},
                                          location.line,
                                          location.column,
                                          std::string{diagnostics.message(id)}}};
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

    auto fail(ParserSourceSpan const& span, std::string_view message)
        -> std::unexpected<lispb::DiagnosticId> {
        return std::unexpected{
            syntax_.sources().diagnostics().add(lispb::DiagnosticSeverity::error, span, message)};
    }

    auto atom(FormId form, std::string_view purpose) -> ParseResult<std::string_view> {
        if (!syntax_.is_bare(form)) {
            return fail(syntax_.token_span(form), std::format("{} must be a symbol", purpose));
        }
        return syntax_.text(form);
    }

    auto keyword(FormId form, std::string_view purpose, bool (*allowed)(LanguageKeyword) noexcept)
        -> ParseResult<LanguageKeyword> {
        auto const name{atom(form, purpose)};
        if (!name) {
            return std::unexpected{name.error()};
        }
        auto const value{syntax_.keyword(form)};
        if (!value || !allowed(*value)) {
            return fail(syntax_.token_span(form), std::format("unknown {} '{}'", purpose, *name));
        }
        return *value;
    }

    auto parse_material(FormId form) -> ParseResult<void> {
        if (syntax_.head_keyword(form) != LanguageKeyword::material) {
            return fail(syntax_.token_span(form), "expected a material declaration");
        }
        auto const count{syntax_.children(form).size()};
        if (count < 2) {
            return fail(syntax_.token_span(form), "material requires a name");
        }
        auto const name_form{syntax_.child(form, 1)};
        auto const name{atom(name_form, "material name")};
        if (!name) {
            return std::unexpected{name.error()};
        }
        if (!syntax_.spelling(name_form).identifier()) {
            return fail(syntax_.token_span(name_form), "invalid material identifier");
        }
        material_.settings.name = syntax_.identifier(name_form);

        std::vector<LanguageKeyword> clauses;
        for (std::size_t index{2}; index < count; ++index) {
            auto const clause{syntax_.child(form, index)};
            auto const items{syntax_.children(clause)};
            if (!syntax_.is_list(clause) || items.empty()) {
                return fail(syntax_.token_span(clause),
                            "material clause must be a list beginning with a symbol");
            }
            auto const kind{keyword(items.front(), "material clause", lispb::is_material_clause)};
            if (!kind) {
                return std::unexpected{kind.error()};
            }
            auto const head{syntax_.text(items.front())};
            if (lispb::is_material_singleton(*kind) || lispb::is_material_output(*kind)) {
                if (std::ranges::contains(clauses, *kind)) {
                    return fail(syntax_.token_span(clause),
                                std::format("duplicate material clause '{}'", head));
                }
                if (items.size() != 2) {
                    return fail(syntax_.token_span(clause),
                                std::format("{} requires one value", head));
                }
                clauses.push_back(*kind);
            }

            ParseResult<void> status;
            switch (*kind) {
                case LanguageKeyword::asset:
                    status = parse_asset(clause);
                    break;
                case LanguageKeyword::domain: {
                    auto const value{
                        keyword(items[1], "material domain", lispb::is_material_domain)};
                    if (!value) {
                        return std::unexpected{value.error()};
                    }
                    material_.settings.domain = *value;
                    break;
                }
                case LanguageKeyword::blend: {
                    auto const value{keyword(items[1], "blend mode", lispb::is_material_blend)};
                    if (!value) {
                        return std::unexpected{value.error()};
                    }
                    material_.settings.blend_mode = *value;
                    break;
                }
                case LanguageKeyword::shading: {
                    auto const value{
                        keyword(items[1], "shading model", lispb::is_material_shading)};
                    if (!value) {
                        return std::unexpected{value.error()};
                    }
                    material_.settings.shading_model = *value;
                    break;
                }
                case LanguageKeyword::two_sided: {
                    auto const value{parse_boolean_setting(items[1], head)};
                    if (!value) {
                        return std::unexpected{value.error()};
                    }
                    material_.settings.flags.set_two_sided(*value);
                    break;
                }
                case LanguageKeyword::disable_depth_test: {
                    auto const value{parse_boolean_setting(items[1], head)};
                    if (!value) {
                        return std::unexpected{value.error()};
                    }
                    material_.settings.flags.set_disable_depth_test(*value);
                    break;
                }
                case LanguageKeyword::adopt_existing: {
                    auto const value{parse_boolean_setting(items[1], head)};
                    if (!value) {
                        return std::unexpected{value.error()};
                    }
                    material_.settings.flags.set_adopt_existing(*value);
                    break;
                }
                case LanguageKeyword::usage:
                    status = parse_usage(clause);
                    break;
                case LanguageKeyword::opacity_mask_clip:
                    status = parse_opacity_mask_clip(clause);
                    break;
                case LanguageKeyword::parameter:
                    status = parse_parameter(clause);
                    break;
                case LanguageKeyword::let_binding:
                    status = parse_binding(clause);
                    break;
                default:
                    assert(lispb::is_material_output(*kind));
                    status = parse_output(clause, *kind);
                    break;
            }
            if (!status) {
                return status;
            }
        }
        for (auto const required : lispb::language_keyword_material_required_values) {
            if (!std::ranges::contains(clauses, required)) {
                return fail(
                    syntax_.token_span(form),
                    std::format("missing material setting '{}'", to_serialized_string(required)));
            }
        }
        return {};
    }

    auto parse_asset(FormId const form) -> ParseResult<void> {
        if (syntax_.kind(syntax_.child(form, 1)) != TokenKind::string) {
            return fail(syntax_.token_span(form), "asset requires one quoted package path");
        }
        auto const path{syntax_.text(syntax_.child(form, 1))};
        auto const leaf_position{path.rfind('/')};
        if (path.empty() || path.front() != '/' || path.find('/', 1) == std::string::npos ||
            leaf_position == std::string::npos || leaf_position == path.size() - 1 ||
            path.substr(leaf_position + 1) != material_.text(material_.settings.name) ||
            path.find('.', leaf_position) != std::string::npos) {
            return fail(syntax_.token_span(syntax_.child(form, 1)),
                        "asset path must be /<mount>/<path>/<material-name>");
        }
        material_.settings.package_path = syntax_.text_id(syntax_.child(form, 1));
        return {};
    }

    auto parse_boolean_setting(FormId value, std::string_view name) -> ParseResult<bool> {
        if (syntax_.kind(value) != TokenKind::boolean) {
            return fail(syntax_.token_span(value),
                        std::format("{} requires 'true' or 'false'", name));
        }
        return syntax_.payload(value) != 0;
    }

    auto parse_usage(FormId form) -> ParseResult<void> {
        auto const usage{
            keyword(syntax_.child(form, 1), "material usage", lispb::is_material_usage)};
        if (!usage) {
            return std::unexpected{usage.error()};
        }
        switch (*usage) {
            case LanguageKeyword::instanced_static_meshes:
                material_.settings.flags.set_used_with_instanced_static_meshes(true);
                break;
            case LanguageKeyword::particle_sprites:
                material_.settings.flags.set_used_with_particle_sprites(true);
                break;
            default:
                std::unreachable();
        }

        return {};
    }

    auto parse_opacity_mask_clip(FormId const form) -> ParseResult<void> {
        auto const value{evaluated_number(syntax_, syntax_.child(form, 1))};
        if (!value || *value < 0.0 || *value > 1.0) {
            return fail(syntax_.token_span(syntax_.child(form, 1)),
                        "opacity-mask-clip must be a finite value from 0 to 1");
        }
        material_.settings.opacity_mask_clip_value = *value;
        return {};
    }

    auto parse_parameter(FormId const form) -> ParseResult<void> {
        auto const count{syntax_.children(form).size()};
        if (count < 4) {
            return fail(syntax_.token_span(form), "parameter requires a type, name, and default");
        }
        auto const kind{
            keyword(syntax_.child(form, 1), "parameter type", lispb::is_material_parameter_kind)};
        if (!kind) {
            return std::unexpected{kind.error()};
        }
        auto const name_form{syntax_.child(form, 2)};
        auto const name{atom(name_form, "parameter name")};
        if (!name) {
            return std::unexpected{name.error()};
        }
        if (!syntax_.spelling(name_form).identifier()) {
            return fail(syntax_.token_span(name_form), "invalid parameter identifier");
        }
        auto const type{*kind == LanguageKeyword::scalar  ? LanguageKeyword::float_
                        : *kind == LanguageKeyword::color ? LanguageKeyword::float4
                                                          : LanguageKeyword::texture};
        auto const name_id{syntax_.identifier(name_form)};
        if (symbols_.contains(name_id)) {
            return fail(syntax_.token_span(name_form),
                        std::format("duplicate parameter or binding '{}'", *name));
        }
        auto const valid_size{type == LanguageKeyword::float4    ? count == 7
                              : type == LanguageKeyword::texture ? count == 4 || count == 6
                                                                 : count == 4};
        if (!valid_size) {
            return fail(syntax_.token_span(form), "parameter default has the wrong arity");
        }

        std::array<double, 4> parameter_defaults{};
        lispb::StringId parameter_texture;
        auto parameter_sampler{LanguageKeyword::linear_color};
        if (type == LanguageKeyword::texture) {
            auto const resolved{resolve_texture(syntax_.child(form, 3))};
            if (!resolved) {
                return std::unexpected{resolved.error()};
            }
            parameter_texture = *resolved;
            if (count == 6) {
                if (syntax_.kind(syntax_.child(form, 4)) != TokenKind::attribute ||
                    syntax_.keyword(syntax_.child(form, 4)) != LanguageKeyword::sampler) {
                    return fail(syntax_.token_span(syntax_.child(form, 4)),
                                "texture parameter supports only the :sampler option");
                }
                auto const sampler{
                    keyword(syntax_.child(form, 5), "texture sampler", lispb::is_material_sampler)};
                if (!sampler) {
                    return std::unexpected{sampler.error()};
                }
                parameter_sampler = *sampler;
            }
        } else {
            auto const components{component_count(type)};
            for (std::size_t index{}; index < components; ++index) {
                auto const value{evaluated_number(syntax_, syntax_.child(form, index + 3))};
                if (!value) {
                    return fail(syntax_.token_span(syntax_.child(form, index + 3)),
                                "parameter default must be finite numeric literals");
                }
                parameter_defaults[index] = *value;
            }
        }

        auto const parameter{material_.parameters.append(name_id,
                                                         type,
                                                         parameter_texture,
                                                         parameter_sampler,
                                                         {},
                                                         material_span(syntax_.token_span(form)),
                                                         parameter_defaults)};
        auto const node{material_.nodes.add_parameter(
            type, material_span(syntax_.token_span(form)), {}, parameter, parameter_sampler)};
        material_.parameters.node[parameter.value] = node;
        symbols_.emplace(name_id, node);
        return {};
    }

    auto parse_binding(FormId const form) -> ParseResult<void> {
        if (syntax_.children(form).size() != 3) {
            return fail(syntax_.token_span(form), "let requires a name and expression");
        }
        auto const name_form{syntax_.child(form, 1)};
        auto const name{atom(name_form, "binding name")};
        if (!name) {
            return std::unexpected{name.error()};
        }
        if (!syntax_.spelling(name_form).identifier()) {
            return fail(syntax_.token_span(name_form), "invalid binding identifier");
        }
        auto const name_id{syntax_.identifier(name_form)};
        if (symbols_.contains(name_id)) {
            return fail(syntax_.token_span(name_form),
                        std::format("binding shadowing is not allowed for '{}'", *name));
        }
        auto const node{evaluated_expression(syntax_.child(form, 2))};
        if (!node) {
            return std::unexpected{node.error()};
        }
        symbols_.emplace(name_id, *node);
        return {};
    }

    auto parse_output(FormId form, LanguageKeyword kind) -> ParseResult<void> {
        auto const node{evaluated_expression(syntax_.child(form, 1))};
        if (!node) {
            return std::unexpected{node.error()};
        }
        material_.outputs.append(kind, *node, material_span(syntax_.token_span(form)));
        return {};
    }

    auto scalar_constant(FormId form, double value) -> NodeHandle {
        return material_.nodes.add_constant(
            LanguageKeyword::float_, material_span(syntax_.span(form)), {}, std::array{value});
    }

    auto evaluated_expression(FormId form) -> ParseResult<NodeHandle> {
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

        return fail(syntax_.span(form), "expected a numeric value or quoted material expression");
    }

    auto expression(FormId const form) -> ParseResult<NodeHandle> {
        if (!syntax_.is_list(form)) {
            if (auto const value{literal_number(syntax_, form)}) {
                return scalar_constant(form, *value);
            }
            if (syntax_.is_bare(form)) {
                auto const found{symbols_.find(syntax_.identifier(form))};
                if (found != symbols_.end()) {
                    return found->second;
                }
                return fail(syntax_.token_span(form),
                            std::format("unknown symbol '{}'", syntax_.text(form)));
            }
            return fail(syntax_.token_span(form),
                        "expected a numeric literal, symbol, or expression");
        }
        auto const items{syntax_.children(form)};
        if (items.empty()) {
            return fail(syntax_.token_span(form), "expression must begin with an operation name");
        }
        auto const operation{
            keyword(items.front(), "expression form", lispb::is_material_operator)};
        if (!operation) {
            return std::unexpected{operation.error()};
        }
        switch (*operation) {
            case LanguageKeyword::float2:
            case LanguageKeyword::float3:
            case LanguageKeyword::float4:
                return vector(form, *operation);
            case LanguageKeyword::add:
                return arithmetic(form, NodeKind::add);
            case LanguageKeyword::subtract:
                return arithmetic(form, NodeKind::subtract);
            case LanguageKeyword::multiply:
                return arithmetic(form, NodeKind::multiply);
            case LanguageKeyword::divide:
                return arithmetic(form, NodeKind::divide);
            case LanguageKeyword::lerp:
                return lerp(form);
            case LanguageKeyword::saturate:
                return saturate(form);
            case LanguageKeyword::step:
                return step(form);
            case LanguageKeyword::time:
                return time(form);
            case LanguageKeyword::texcoord:
                return texcoord(form);
            case LanguageKeyword::per_instance_custom_data:
                return per_instance_custom_data(form);
            case LanguageKeyword::sample:
                return sample(form);
            case LanguageKeyword::texture:
                return texture(form);
            case LanguageKeyword::swizzle:
                return swizzle(form);
            case LanguageKeyword::transform_position:
                return transform_position(form);
            case LanguageKeyword::scene_texture:
                return scene_texture(form);
            case LanguageKeyword::shader_call:
                return shader_call(form);
            case LanguageKeyword::custom:
                return custom(form);
            case LanguageKeyword::sin:
                return trigonometric(form, NodeKind::sine);
            case LanguageKeyword::cos:
                return trigonometric(form, NodeKind::cosine);
            case LanguageKeyword::world_position:
                return standard_value(form, NodeKind::world_position, LanguageKeyword::float3);
            case LanguageKeyword::object_position:
                return standard_value(form, NodeKind::object_position, LanguageKeyword::float3);
            case LanguageKeyword::pixel_normal:
                return standard_value(form, NodeKind::pixel_normal, LanguageKeyword::float3);
            case LanguageKeyword::vertex_normal:
                return standard_value(form, NodeKind::vertex_normal, LanguageKeyword::float3);
            case LanguageKeyword::camera_vector:
                return standard_value(form, NodeKind::camera_vector, LanguageKeyword::float3);
            case LanguageKeyword::camera_position:
                return standard_value(form, NodeKind::camera_position, LanguageKeyword::float3);
            case LanguageKeyword::vertex_color:
                return standard_value(form, NodeKind::vertex_color, LanguageKeyword::float4);
            default:
                std::unreachable();
        }
    }

    auto vector(FormId const form, LanguageKeyword const type) -> ParseResult<NodeHandle> {
        auto const components{component_count(type)};
        if (syntax_.children(form).size() != components + 1) {
            return fail(syntax_.token_span(form), "vector constructor has the wrong arity");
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
        for (std::size_t index{}; index < components; ++index) {
            auto const component{expression(syntax_.child(form, index + 1))};
            if (!component) {
                return std::unexpected{component.error()};
            }
            if (material_.nodes.type(*component) != LanguageKeyword::float_) {
                return fail(syntax_.token_span(syntax_.child(form, index + 1)),
                            "vector constructor components must be scalar values");
            }
            inputs[index] = *component;
        }
        return material_.nodes.add(NodeKind::vector_constructor,
                                   type,
                                   material_span(syntax_.token_span(form)),
                                   std::span{inputs}.first(components));
    }

    auto arithmetic(FormId const form, NodeKind const kind) -> ParseResult<NodeHandle> {
        auto const is_nary{kind == NodeKind::add || kind == NodeKind::multiply};
        auto const count{syntax_.children(form).size()};
        if (count < 3 || (!is_nary && count != 3)) {
            return fail(syntax_.token_span(form),
                        is_nary ? "addition and multiplication require at least two operands"
                                : "subtraction and division require two operands");
        }

        std::vector<NodeHandle> inputs;
        inputs.reserve(count - 1);
        auto type{LanguageKeyword::float_};
        for (std::size_t index{1}; index < count; ++index) {
            auto const input{expression(syntax_.child(form, index))};
            if (!input) {
                return std::unexpected{input.error()};
            }
            auto const promoted{promote_value_types(type, material_.nodes.type(*input))};
            if (!promoted) {
                return fail(syntax_.token_span(form),
                            "arithmetic operands must be compatible scalar/vector values");
            }
            type = *promoted;
            inputs.push_back(*input);
        }
        return material_.nodes.add(kind, type, material_span(syntax_.token_span(form)), inputs);
    }

    auto time(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 1) {
            return fail(syntax_.token_span(form), "time requires no operands");
        }
        return material_.nodes.add(
            NodeKind::time, LanguageKeyword::float_, material_span(syntax_.token_span(form)), {});
    }

    auto trigonometric(FormId const form, NodeKind const kind) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            return fail(syntax_.token_span(form),
                        std::format("{} requires one operand", syntax_.head(form)));
        }
        auto const input{expression(syntax_.child(form, 1))};
        if (!input) {
            return std::unexpected{input.error()};
        }
        if (material_.nodes.type(*input) != LanguageKeyword::float_) {
            return fail(syntax_.token_span(form),
                        std::format("{} requires a scalar operand", syntax_.head(form)));
        }
        return material_.nodes.add(kind,
                                   LanguageKeyword::float_,
                                   material_span(syntax_.token_span(form)),
                                   std::array{*input});
    }

    auto lerp(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 4) {
            return fail(syntax_.token_span(form), "lerp requires three operands");
        }
        auto const first{expression(syntax_.child(form, 1))};
        if (!first) {
            return std::unexpected{first.error()};
        }
        auto const second{expression(syntax_.child(form, 2))};
        if (!second) {
            return std::unexpected{second.error()};
        }
        auto const type{
            promote_value_types(material_.nodes.type(*first), material_.nodes.type(*second))};
        if (!type) {
            return fail(syntax_.token_span(form), "lerp operands are not compatible");
        }
        auto const alpha{expression(syntax_.child(form, 3))};
        if (!alpha) {
            return std::unexpected{alpha.error()};
        }
        auto const alpha_type{material_.nodes.type(*alpha)};
        if (alpha_type != LanguageKeyword::float_ && alpha_type != *type) {
            return fail(syntax_.token_span(form), "lerp operands are not compatible");
        }
        return material_.nodes.add(NodeKind::lerp,
                                   *type,
                                   material_span(syntax_.token_span(form)),
                                   std::array{*first, *second, *alpha});
    }

    auto saturate(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            return fail(syntax_.token_span(form), "saturate requires one operand");
        }
        auto const input{expression(syntax_.child(form, 1))};
        if (!input) {
            return std::unexpected{input.error()};
        }
        auto const type{material_.nodes.type(*input)};
        if (!lispb::is_material_numeric_type(type)) {
            return fail(syntax_.token_span(form), "saturate requires a numeric operand");
        }
        return material_.nodes.add(
            NodeKind::saturate, type, material_span(syntax_.token_span(form)), std::array{*input});
    }

    auto step(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 3) {
            return fail(syntax_.token_span(form), "step requires an edge and value");
        }
        auto const edge{expression(syntax_.child(form, 1))};
        if (!edge) {
            return std::unexpected{edge.error()};
        }
        if (material_.nodes.type(*edge) != LanguageKeyword::float_) {
            return fail(syntax_.token_span(form), "step requires scalar operands");
        }
        auto const value{expression(syntax_.child(form, 2))};
        if (!value) {
            return std::unexpected{value.error()};
        }
        if (material_.nodes.type(*value) != LanguageKeyword::float_) {
            return fail(syntax_.token_span(form), "step requires scalar operands");
        }
        return material_.nodes.add(NodeKind::step,
                                   LanguageKeyword::float_,
                                   material_span(syntax_.token_span(form)),
                                   std::array{*edge, *value});
    }

    auto texcoord(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            return fail(syntax_.token_span(form), "texcoord requires one index");
        }
        auto const value{evaluated_index(syntax_, syntax_.child(form, 1))};
        if (!value || *value > 7) {
            return fail(syntax_.token_span(syntax_.child(form, 1)),
                        "texture-coordinate index must be an integer from 0 to 7");
        }
        return material_.nodes.add_texture_coordinate(LanguageKeyword::float2,
                                                      material_span(syntax_.token_span(form)),
                                                      {},
                                                      static_cast<unsigned>(*value));
    }

    auto sample(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 3) {
            return fail(syntax_.token_span(form),
                        "sample requires a texture and float2 coordinates");
        }
        auto const texture{expression(syntax_.child(form, 1))};
        if (!texture) {
            return std::unexpected{texture.error()};
        }
        if (material_.nodes.type(*texture) != LanguageKeyword::texture) {
            return fail(syntax_.token_span(form), "sample requires arguments (texture, float2)");
        }
        auto const coordinates{expression(syntax_.child(form, 2))};
        if (!coordinates) {
            return std::unexpected{coordinates.error()};
        }
        if (material_.nodes.type(*coordinates) != LanguageKeyword::float2) {
            return fail(syntax_.token_span(form), "sample requires arguments (texture, float2)");
        }
        return material_.nodes.add_sample(LanguageKeyword::float4,
                                          material_span(syntax_.token_span(form)),
                                          std::array{*texture, *coordinates},
                                          material_.nodes.texture_sampler_type(*texture));
    }

    auto resolve_texture(FormId const path_form) -> ParseResult<lispb::StringId> {
        if (syntax_.kind(path_form) != TokenKind::string) {
            return fail(syntax_.token_span(path_form), "texture path must be quoted");
        }
        auto resolved{resolver_.resolve == nullptr
                          ? std::nullopt
                          : resolver_.resolve(resolver_.ctx, syntax_.text(path_form))};
        if (!resolved) {
            return fail(syntax_.token_span(path_form),
                        std::format("unresolved texture asset '{}'", syntax_.text(path_form)));
        }
        auto const path{material_.intern(*resolved)};
        if (std::ranges::find(material_.texture_dependencies, path) ==
            material_.texture_dependencies.end()) {
            material_.texture_dependencies.push_back(path);
        }
        return path;
    }

    auto texture(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            return fail(syntax_.token_span(form), "texture requires one quoted asset path");
        }
        auto texture_path{resolve_texture(syntax_.child(form, 1))};
        if (!texture_path) {
            return std::unexpected{texture_path.error()};
        }
        return material_.nodes.add_texture_object(LanguageKeyword::texture,
                                                  material_span(syntax_.token_span(form)),
                                                  {},
                                                  *texture_path,
                                                  LanguageKeyword::linear_color);
    }

    auto swizzle(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 3) {
            return fail(syntax_.token_span(form),
                        "swizzle requires an expression and component mask");
        }
        auto const input{expression(syntax_.child(form, 1))};
        if (!input) {
            return std::unexpected{input.error()};
        }
        auto const mask{atom(syntax_.child(form, 2), "component mask")};
        if (!mask) {
            return std::unexpected{mask.error()};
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
            return fail(
                syntax_.token_span(syntax_.child(form, 2)),
                "component mask must select ordered, unique components present in the input");
        }
        static constexpr std::array result_types{LanguageKeyword::float_,
                                                 LanguageKeyword::float2,
                                                 LanguageKeyword::float3,
                                                 LanguageKeyword::float4};
        auto const result_type{result_types[mask->size() - 1]};
        return material_.nodes.add_component_mask(result_type,
                                                  material_span(syntax_.token_span(form)),
                                                  std::array{*input},
                                                  syntax_.identifier(syntax_.child(form, 2)));
    }

    auto standard_value(FormId const form, NodeKind const kind, LanguageKeyword const type)
        -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 1) {
            return fail(syntax_.token_span(form), "standard material value requires no operands");
        }
        return material_.nodes.add(kind, type, material_span(syntax_.token_span(form)), {});
    }

    auto transform_position(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 4) {
            return fail(syntax_.token_span(form),
                        "transform-position requires source space, destination space, and value");
        }
        auto const source_space{keyword(
            syntax_.child(form, 1), "source position space", lispb::is_material_position_space)};
        if (!source_space) {
            return std::unexpected{source_space.error()};
        }
        auto const destination_space{keyword(syntax_.child(form, 2),
                                             "destination position space",
                                             lispb::is_material_position_space)};
        if (!destination_space) {
            return std::unexpected{destination_space.error()};
        }
        if (*source_space == *destination_space) {
            return fail(syntax_.token_span(form),
                        "transform-position requires two distinct supported spaces");
        }
        auto const input{expression(syntax_.child(form, 3))};
        if (!input) {
            return std::unexpected{input.error()};
        }
        if (material_.nodes.type(*input) != LanguageKeyword::float3) {
            return fail(syntax_.token_span(syntax_.child(form, 3)),
                        "transform-position value must be float3");
        }
        return material_.nodes.add_transform_position(LanguageKeyword::float3,
                                                      material_span(syntax_.token_span(form)),
                                                      std::array{*input},
                                                      *source_space,
                                                      *destination_space);
    }

    auto scene_texture(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            return fail(syntax_.token_span(form), "scene-texture requires one value");
        }
        auto const texture{
            keyword(syntax_.child(form, 1), "scene texture", lispb::is_material_scene_texture)};
        if (!texture) {
            return std::unexpected{texture.error()};
        }
        auto const type{*texture == LanguageKeyword::scene_depth ? LanguageKeyword::float_
                                                                 : LanguageKeyword::float4};
        return material_.nodes.add_scene_texture(
            type, material_span(syntax_.token_span(form)), {}, *texture);
    }

    struct TypedInputs {
        std::vector<NodeHandle> nodes;
        std::vector<CustomInputId> declarations;
    };

    auto typed_inputs(FormId list, NodeKind kind) -> ParseResult<TypedInputs> {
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
                return fail(syntax_.token_span(declaration),
                            std::format("{} input must be (name type expression)", label));
            }

            auto const fields{syntax_.children(declaration)};
            auto const name{
                atom(fields[0], shader ? "shader-call input name" : "custom input name")};
            if (!name) {
                return std::unexpected{name.error()};
            }
            if (!syntax_.spelling(fields[0]).identifier()) {
                return fail(syntax_.token_span(fields[0]),
                            std::format("invalid {} input name", label));
            }
            auto const type{keyword(fields[1],
                                    shader ? "shader-call input type" : "custom input type",
                                    lispb::is_material_value_type)};
            if (!type) {
                return std::unexpected{type.error()};
            }

            auto const name_id{syntax_.identifier(fields[0])};
            if (!names.insert(name_id).second) {
                return fail(syntax_.token_span(fields[0]),
                            std::format("duplicate {} input '{}'", label, *name));
            }

            auto const input{expression(fields[2])};
            if (!input) {
                return std::unexpected{input.error()};
            }
            if (material_.nodes.type(*input) != *type) {
                return fail(
                    syntax_.token_span(declaration),
                    std::format("{} input expression does not match its declared type", label));
            }

            result.nodes.push_back(*input);
            result.declarations.push_back(
                material_.nodes.input_declarations.append(name_id, *type));
        }
        return result;
    }

    auto shader_call(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 5) {
            return fail(syntax_.token_span(form),
                        "shader-call requires result type, include path, function, and input list");
        }
        auto const result_type{keyword(
            syntax_.child(form, 1), "shader-call result type", lispb::is_material_numeric_type)};
        if (!result_type) {
            return std::unexpected{result_type.error()};
        }
        auto const path_form{syntax_.child(form, 2)};
        if (syntax_.kind(path_form) != TokenKind::string || syntax_.text(path_form).empty() ||
            syntax_.text(path_form).front() != '/' ||
            !(syntax_.text(path_form).ends_with(".ush") ||
              syntax_.text(path_form).ends_with(".usf"))) {
            return fail(syntax_.token_span(path_form),
                        "shader-call requires an absolute virtual .ush or .usf path");
        }
        auto const function_form{syntax_.child(form, 3)};
        auto const function{atom(function_form, "shader function")};
        if (!function) {
            return std::unexpected{function.error()};
        }
        if (!syntax_.spelling(function_form).identifier()) {
            return fail(syntax_.token_span(function_form), "invalid shader function name");
        }
        auto const decls{syntax_.child(form, 4)};
        if (!syntax_.is_list(decls)) {
            return fail(syntax_.token_span(decls), "shader-call inputs must be a list");
        }

        auto const inputs{typed_inputs(decls, NodeKind::shader_call)};
        if (!inputs) {
            return std::unexpected{inputs.error()};
        }
        return material_.nodes.add_shader_call(*result_type,
                                               material_span(syntax_.token_span(form)),
                                               inputs->nodes,
                                               syntax_.text_id(path_form),
                                               syntax_.identifier(function_form),
                                               inputs->declarations);
    }

    auto per_instance_custom_data(FormId const form) -> ParseResult<NodeHandle> {
        if (syntax_.children(form).size() != 2) {
            return fail(syntax_.token_span(form), "per-instance-custom-data requires one index");
        }
        auto const value{evaluated_index(syntax_, syntax_.child(form, 1))};
        if (!value || *value > std::numeric_limits<std::int32_t>::max()) {
            return fail(syntax_.token_span(syntax_.child(form, 1)),
                        "per-instance custom-data index must be a non-negative integer");
        }
        return material_.nodes.add_per_instance_custom_data(LanguageKeyword::float_,
                                                            material_span(syntax_.token_span(form)),
                                                            {},
                                                            static_cast<unsigned>(*value));
    }

    auto custom(FormId const form) -> ParseResult<NodeHandle> {
        auto const count{syntax_.children(form).size()};
        if (count < 4) {
            return fail(syntax_.token_span(form),
                        "custom requires a result type, input list, and HLSL");
        }
        auto const result_type{
            keyword(syntax_.child(form, 1), "custom result type", lispb::is_material_numeric_type)};
        if (!result_type) {
            return std::unexpected{result_type.error()};
        }
        auto const decls{syntax_.child(form, 2)};
        if (!syntax_.is_list(decls)) {
            return fail(syntax_.token_span(decls), "custom inputs must be a list");
        }
        auto const inputs{typed_inputs(decls, NodeKind::custom)};
        if (!inputs) {
            return std::unexpected{inputs.error()};
        }
        lispb::StringId description;

        std::size_t index{3};
        if (index < count && syntax_.kind(syntax_.child(form, index)) == TokenKind::attribute) {
            if (syntax_.keyword(syntax_.child(form, index)) != LanguageKeyword::description ||
                index + 1 >= count ||
                syntax_.kind(syntax_.child(form, index + 1)) != TokenKind::string) {
                return fail(syntax_.token_span(syntax_.child(form, index)),
                            "custom supports only :description followed by a string");
            }
            description = syntax_.text_id(syntax_.child(form, index + 1));
            index += 2;
        }
        std::string code;
        for (; index < count; ++index) {
            if (syntax_.kind(syntax_.child(form, index)) != TokenKind::string) {
                return fail(syntax_.token_span(syntax_.child(form, index)),
                            "custom HLSL must be one or more strings");
            }
            code += syntax_.text(syntax_.child(form, index));
        }
        if (code.empty()) {
            return fail(syntax_.token_span(form), "custom HLSL must not be empty");
        }
        return material_.nodes.add_custom(*result_type,
                                          material_span(syntax_.token_span(form)),
                                          inputs->nodes,
                                          description,
                                          material_.strings->intern(code),
                                          inputs->declarations);
    }

    lispb::Syntax& syntax_;
    lispb::SourceFileId source_;
    TextureResolver resolver_;
    MaterialIR& material_;
    std::unordered_map<lispb::StringId, NodeHandle> symbols_;
    std::vector<lispb::StringId> span_paths_;
};

}

auto analyze_declaration(lispb::Syntax& syntax,
                         lispb::SourceFileId source,
                         lispb::FormId declaration,
                         TextureResolver resolver,
                         MaterialIR& material) -> std::expected<void, Diagnostic> {
    return Analyzer{syntax, source, resolver, material}.analyze_declaration(declaration);
}

}
