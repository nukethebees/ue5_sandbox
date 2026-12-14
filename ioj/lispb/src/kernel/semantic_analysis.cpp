#include "semantic_analysis.h"

#include <lispb/cpp/identifiers.h>
#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/kernel/document.h>
#include <lispb/kernel/expression_id.h>
#include <lispb/kernel/expression_kind.h>
#include <lispb/kernel/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace lispb::kernel {
namespace {

using lispb::FormId;
using lispb::SourceSpan;
using lispb::TokenKind;

class SemanticAnalyzer {
  public:
    SemanticAnalyzer(lispb::Syntax& syntax,
                     Document& document,
                     lispb::SourceFileId const file,
                     lispb::HandleRange const forms)
        : syntax_{syntax}
        , document_{document}
        , file_{file}
        , forms_{forms} {}

    void analyze_declarations() {
        auto const initial_modules{document_.modules.size()};
        std::set<lispb::StringId> names;
        std::set<std::filesystem::path> output_paths;
        for (std::size_t index{}; index < initial_modules; ++index) {
            auto const module{ModuleId{static_cast<std::uint32_t>(index)}};
            names.insert(document_.modules.name(module));
            auto const emission{*document_.modules.emission(module)};
            output_paths.insert(document_.strings.view(document_.emissions.header(emission)));
            output_paths.insert(document_.strings.view(document_.emissions.source(emission)));
            if (auto const tests{document_.emissions.tests(emission)}) {
                output_paths.insert(document_.strings.view(*tests));
            }
        }

        for (std::uint32_t i{}; i < forms_.count; ++i) {
            auto const form{syntax_.forms(forms_)[i]};
            auto module{parse_module(form)};
            if (!names.insert(document_.modules.name(module)).second) {
                syntax_.fail(document_.modules.span(module),
                             std::format("duplicate kernel module '{}'",
                                         document_.strings.view(document_.modules.name(module))));
            }
            auto const emission{*document_.modules.emission(module)};
            std::vector<lispb::StringId> paths{document_.emissions.header(emission),
                                               document_.emissions.source(emission)};
            if (document_.emissions.tests(emission)) {
                paths.push_back(*document_.emissions.tests(emission));
            }
            for (auto const output_path : paths) {
                if (!output_paths.insert(document_.strings.view(output_path)).second) {
                    syntax_.fail(document_.emissions.span(emission),
                                 std::format("duplicate generated output path '{}'",
                                             document_.strings.view(output_path)));
                }
            }
        }
        if (document_.modules.size() == initial_modules) {
            syntax_.fail(syntax_.sources().span(file_, 0, 0),
                         "document must contain at least one kernel-module");
        }
    }
  private:
    auto parse_expression(FormId const form,
                          OperationId const owner,
                          std::vector<bool>& used_operands) const -> ExpressionId {
        auto& expressions{document_.expressions};
        if (!syntax_.is_list(form)) {
            switch (syntax_.kind(form)) {
                case TokenKind::integer:
                    return expressions.literal(syntax_.literal_integer(form), syntax_.span(form));
                case TokenKind::float32:
                    return expressions.literal(syntax_.literal_float32(form), syntax_.span(form));
                case TokenKind::float64:
                    return expressions.literal(syntax_.literal_float64(form), syntax_.span(form));
                default:
                    break;
            }

            auto const value{syntax_.text(
                syntax_.bare_form(form, "expected operand reference or numeric literal"))};
            if (!cpp::is_identifier(value)) {
                syntax_.fail(syntax_.span(form), "expected operand reference or numeric literal");
            }

            auto const operand_name{syntax_.identifier(form)};
            auto const operands{document_.operations.operands(owner)};
            auto const found{std::ranges::find_if(operands, [&](auto const& operand) {
                return document_.operands.name(operand) == operand_name;
            })};
            if (found == operands.end()) {
                syntax_.fail(form,
                             std::format("expression references unknown operand '{}'", value));
            }

            auto const index{static_cast<std::size_t>(found - operands.begin())};
            used_operands[index] = true;
            return expressions.reference(*found, syntax_.token_span(form));
        }

        auto const operation{syntax_.head_keyword(form)};
        if (!operation && syntax_.head_symbol(form).value == 0) {
            syntax_.fail(form, "expected expression form");
        }
        if (operation == LanguageKeyword::constant) {
            syntax_.require_count(form, 2, "expected '(constant nan|infinity|negative-infinity)'");
            auto const name{syntax_.bare_form(syntax_.children(form)[1], "expected constant name")};
            auto const constant{syntax_.keyword(name, "constant", is_kernel_constant)};
            return expressions.constant(constant, syntax_.token_span(form));
        }

        syntax_.require_count(form, 3, "expected binary expression '(operator lhs rhs)'");
        if (!operation || !is_kernel_binary_operator(*operation)) {
            syntax_.fail(syntax_.children(form)[0],
                         std::format("unsupported expression operator '{}'", syntax_.head(form)));
        }
        auto const left{parse_expression(syntax_.children(form)[1], owner, used_operands)};
        auto const right{parse_expression(syntax_.children(form)[2], owner, used_operands)};
        return expressions.binary(*operation, left, right, syntax_.token_span(form));
    }

    void parse_operation_expression(OperationId const operation, lispb::FormId const form) const {
        std::vector<bool> used_operands(document_.operations.operands(operation).size());
        auto& evaluator{syntax_.evaluator()};
        auto const id{evaluator.evaluate(form)};
        using lispb::ValueKind;
        auto& expression{document_.operations.expression(operation)};
        switch (id.kind()) {
            case ValueKind::syntax:
                expression = parse_expression(evaluator.quoted(id), operation, used_operands);
                break;
            case ValueKind::integer: {
                auto const integer{evaluator.integer(id)};
                expression = document_.expressions.literal(integer, syntax_.span(form));
                break;
            }
            case ValueKind::float32:
                expression =
                    document_.expressions.literal(evaluator.float32(id), syntax_.span(form));
                break;
            case ValueKind::float64:
                expression =
                    document_.expressions.literal(evaluator.float64(id), syntax_.span(form));
                break;
            case ValueKind::boolean:
            case ValueKind::string:
                syntax_.fail(syntax_.span(form),
                             "expected numeric value or quoted kernel expression");
        }
        auto const count{document_.operations.operands(operation).size()};
        for (std::size_t index{}; index < count; ++index) {
            if (!used_operands[index]) {
                auto const& operand{document_.operations.operands(operation)[index]};
                syntax_.fail(document_.operands.span(operand),
                             std::format("unused operand '{}'",
                                         document_.strings.view(document_.operands.name(operand))));
            }
        }
    }

    void parse_storage(FormId const form, OperandId const operand) const {
        auto parse_one = [&](FormId const item) {
            auto const value{syntax_.bare_form(item, "expected 'array' or 'scalar'")};
            return syntax_.keyword(value, "operand storage", is_kernel_storage);
        };

        if (syntax_.is_list(form)) {
            if (syntax_.children(form).empty()) {
                syntax_.fail(form, "operand storage list must not be empty");
            }
            for (auto const& item : syntax_.children(form)) {
                auto const storage{parse_one(item)};
                if (std::ranges::find(document_.operands.storage(operand), storage) !=
                    document_.operands.storage(operand).end()) {
                    syntax_.fail(item, "duplicate operand storage");
                }
                document_.operands.append_storage(operand, storage);
            }
        } else {
            document_.operands.append_storage(operand, parse_one(form));
        }
    }

    auto parse_variant(FormId const form, OperationId const operation) const -> VariantId {
        auto const kind{syntax_.head_keyword(form)};
        if (!kind || !is_kernel_variant(*kind)) {
            if (syntax_.head_symbol(form).value == 0) {
                syntax_.fail(form, "expected variant form");
            }
            syntax_.fail(form, std::format("unknown variant '{}'", syntax_.head(form)));
        }
        auto const in_place{*kind == LanguageKeyword::in_place};
        FormId target{};
        if (in_place) {
            syntax_.require_count(form, 3, "expected '(in-place target public_name)'");
            target = syntax_.bare_form(syntax_.child(form, 1), "expected in-place target");
        } else {
            syntax_.require_count(form, 2, "expected '(out-of-place public_name)'");
        }
        auto const name{
            syntax_.bare_form(syntax_.children(form).back(), "expected public function name")};
        if (!cpp::is_identifier(syntax_.text(name))) {
            syntax_.fail(name, "public function name must be a C++ identifier");
        }
        std::optional<OperandId> operand;
        if (in_place) {
            auto const target_id{syntax_.identifier(target)};
            auto const operands{document_.operations.operands(operation)};
            auto const found{std::ranges::find_if(
                operands, [&](auto id) { return document_.operands.name(id) == target_id; })};
            if (found == operands.end()) {
                syntax_.fail(form,
                             std::format("unknown in-place target '{}'", syntax_.text(target)));
            }
            operand = *found;
        }
        return document_.variants.add(
            *kind, syntax_.identifier(name), operand, syntax_.token_span(form));
    }

    auto resolve_type_set(ModuleId const module, FormId const form) const -> TypeSetId {
        auto const name{syntax_.bare_form(form, "expected type-set name")};
        auto const found{
            std::ranges::find_if(document_.modules.type_sets(module), [&](auto const& type_set) {
                return document_.type_sets.name(type_set) == syntax_.identifier(name);
            })};
        if (found == document_.modules.type_sets(module).end()) {
            syntax_.fail(form, std::format("unknown type-set '{}'", syntax_.text(name)));
        }
        return *found;
    }

    auto parse_operation(FormId const form, ModuleId const module, LanguageKeyword kind) const
        -> OperationId {
        syntax_.require_count(form, 2, "expected '(map|component-map name ...)'", false);
        auto const is_component_map{kind == LanguageKeyword::component_map};
        auto const name{syntax_.bare_form(syntax_.children(form)[1], "expected map name")};
        if (!cpp::is_identifier(syntax_.text(name))) {
            syntax_.fail(name, "map name must be a C++ identifier");
        }

        auto const result{
            document_.operations.add(kind, syntax_.identifier(name), syntax_.token_span(form))};
        std::set<LanguageKeyword> fields;
        std::set<lispb::StringId> operand_names;
        std::optional<lispb::FormId> expression_form;
        std::optional<lispb::FormId> variants_form;
        auto const count{syntax_.children(form).size()};
        for (std::size_t index{2}; index < count; ++index) {
            auto const field{syntax_.children(form)[index]};
            auto const field_kind{syntax_.head_keyword(field)};
            if (!field_kind || !is_kernel_operation_field(*field_kind)) {
                if (syntax_.head_symbol(field).value == 0) {
                    syntax_.fail(field, "expected map field form");
                }
                syntax_.fail(field, std::format("unknown map field '{}'", syntax_.head(field)));
            }
            if (field_kind == lispb::LanguageKeyword::operand ||
                field_kind == lispb::LanguageKeyword::component_operand) {
                if (field_kind == lispb::LanguageKeyword::component_operand && !is_component_map) {
                    syntax_.fail(field, "component-operand is valid only in component-map");
                }
                syntax_.require_count(field, 3, "expected '(operand name storage)'");
                auto const operand_name{
                    syntax_.bare_form(syntax_.children(field)[1], "expected operand name")};
                if (!cpp::is_identifier(syntax_.text(operand_name))) {
                    syntax_.fail(operand_name, "operand name must be a C++ identifier");
                }
                if (!operand_names.insert(syntax_.identifier(operand_name)).second) {
                    syntax_.fail(operand_name,
                                 std::format("duplicate operand '{}'", syntax_.text(operand_name)));
                }
                auto const operand{document_.operands.add(
                    syntax_.identifier(operand_name),
                    syntax_.token_span(field),
                    field_kind == lispb::LanguageKeyword::component_operand)};
                parse_storage(syntax_.children(field)[2], operand);
                document_.operations.append_operands(result, operand);
                continue;
            }
            if (!fields.insert(*field_kind).second) {
                syntax_.fail(field, std::format("duplicate map field '{}'", syntax_.head(field)));
            }
            switch (*field_kind) {
                case LanguageKeyword::components: {
                    if (!is_component_map || syntax_.children(field).size() < 3) {
                        syntax_.fail(field, "component-map requires at least two component names");
                    }
                    std::set<lispb::StringId> components;
                    auto const component_count{syntax_.children(field).size()};
                    for (std::size_t component_index{1}; component_index < component_count;
                         ++component_index) {
                        auto const component{syntax_.bare_form(
                            syntax_.children(field)[component_index], "expected component name")};
                        if (!cpp::is_identifier(syntax_.text(component)) ||
                            !components.insert(syntax_.identifier(component)).second) {
                            syntax_.fail(component,
                                         "component names must be unique C++ identifiers");
                        }
                        document_.operations.append_components(result,
                                                               syntax_.identifier(component));
                    }
                    break;
                }
                case LanguageKeyword::types:
                    syntax_.require_count(field, 2, "expected '(types type_set)'");
                    document_.operations.type_set(result) =
                        resolve_type_set(module, syntax_.children(field)[1]);
                    break;
                case LanguageKeyword::output: {
                    syntax_.require_count(field, 2, "expected '(output name)'");
                    auto const output{
                        syntax_.bare_form(syntax_.child(field, 1), "expected output name")};
                    document_.operations.output(result) = syntax_.identifier(output);
                    if (!cpp::is_identifier(syntax_.text(output))) {
                        syntax_.fail(output, "output name must be a C++ identifier");
                    }
                    break;
                }
                case LanguageKeyword::expression:
                    syntax_.require_count(field, 2, "expected '(expression expression)'");
                    expression_form = syntax_.children(field)[1];
                    break;
                case LanguageKeyword::variants:
                    syntax_.require_count(field, 2, "variants must not be empty", false);
                    variants_form = field;
                    break;
                case LanguageKeyword::aliasing: {
                    syntax_.require_count(
                        field, 2, "expected '(aliasing output-disjoint|pairwise-disjoint)'");
                    auto const policy{
                        syntax_.bare_form(syntax_.children(field)[1], "expected aliasing policy")};
                    document_.operations.aliasing(result) =
                        syntax_.keyword(policy, "aliasing policy", is_kernel_aliasing);
                    break;
                }
                default:
                    std::unreachable();
            }
        }

        if (document_.operations.type_set(result).value == 0xffffffff ||
            document_.operations.output(result).value == 0 ||
            document_.operations.operands(result).empty() || !variants_form || !expression_form) {
            syntax_.fail(form, "map requires types, operands, output, expression, and variants");
        }
        if (is_component_map &&
            (document_.operations.components(result).empty() ||
             std::ranges::none_of(document_.operations.operands(result), [&](auto const operand) {
                 return document_.operands.is_component(operand);
             }))) {
            syntax_.fail(form,
                         "component-map requires components and at least one component-operand");
        }
        if (operand_names.contains(document_.operations.output(result))) {
            syntax_.fail(form, "output name must differ from operand names");
        }

        parse_operation_expression(result, *expression_form);
        auto const variants{*variants_form};
        auto const variant_count{syntax_.children(variants).size()};
        for (std::size_t index{1}; index < variant_count; ++index) {
            document_.operations.append_variants(
                result, parse_variant(syntax_.children(variants)[index], result));
        }

        std::set<OperandId> in_place_targets;
        bool has_out_of_place{};
        for (auto const variant : document_.operations.variants(result)) {
            if (document_.variants.kind(variant) == lispb::LanguageKeyword::out_of_place) {
                if (has_out_of_place) {
                    syntax_.fail(document_.variants.span(variant),
                                 "duplicate generated variant 'out-of-place'");
                }
                has_out_of_place = true;
                auto const has_array_operand{std::ranges::any_of(
                    document_.operations.operands(result), [&](auto const operand) {
                        return std::ranges::find(document_.operands.storage(operand),
                                                 lispb::LanguageKeyword::array) !=
                               document_.operands.storage(operand).end();
                    })};
                if (!has_array_operand) {
                    syntax_.fail(document_.variants.span(variant),
                                 "out-of-place map must allow at least one array operand");
                }
            } else {
                auto const target{*document_.variants.target(variant)};
                if (!in_place_targets.insert(target).second) {
                    syntax_.fail(
                        document_.variants.span(variant),
                        std::format("duplicate generated variant 'in-place:{}'",
                                    document_.strings.view(document_.operands.name(target))));
                }
                if (is_component_map && !document_.operands.is_component(target)) {
                    syntax_.fail(document_.variants.span(variant),
                                 "component-map in-place target must be a component-operand");
                }
            }
        }
        return result;
    }

    void validate_expression_type(ExpressionId const expression,
                                  lispb::LanguageKeyword const type) const {
        if (expression.kind() == ExpressionKind::constant &&
            (type == lispb::LanguageKeyword::int32 || type == lispb::LanguageKeyword::uint32)) {
            syntax_.fail(document_.expressions.span(expression),
                         std::format("constant is not supported by integral concrete type '{}'",
                                     to_serialized_string(type)));
        }
        if (expression.kind() == ExpressionKind::integer) {
            auto const integer{document_.expressions.integer(expression)};
            if ((type == lispb::LanguageKeyword::int32 &&
                 (integer < std::numeric_limits<std::int32_t>::min() ||
                  integer > std::numeric_limits<std::int32_t>::max())) ||
                (type == lispb::LanguageKeyword::uint32 &&
                 (integer.negative || integer > std::numeric_limits<std::uint32_t>::max()))) {
                syntax_.fail(document_.expressions.span(expression),
                             std::format("literal '{}' is not representable as {}",
                                         lispb::to_string(integer),
                                         to_serialized_string(type)));
            }
        }
        if (expression.kind() == ExpressionKind::float32 ||
            expression.kind() == ExpressionKind::float64) {
            auto const value{expression.kind() == ExpressionKind::float32
                                 ? static_cast<double>(document_.expressions.float32(expression))
                                 : document_.expressions.float64(expression)};
            if (type == lispb::LanguageKeyword::int32) {
                if (std::trunc(value) != value ||
                    value < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
                    value > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
                    syntax_.fail(document_.expressions.span(expression),
                                 std::format("literal '{}' is not representable as int32", value));
                }
            } else if (type == lispb::LanguageKeyword::uint32) {
                if (std::trunc(value) != value || value < 0.0 ||
                    value > static_cast<double>(std::numeric_limits<std::uint32_t>::max())) {
                    syntax_.fail(document_.expressions.span(expression),
                                 std::format("literal '{}' is not representable as uint32", value));
                }
            } else if (type == lispb::LanguageKeyword::float_) {
                auto const magnitude{std::abs(value)};
                if (magnitude > static_cast<double>(std::numeric_limits<float>::max()) ||
                    (magnitude != 0.0 &&
                     magnitude < static_cast<double>(std::numeric_limits<float>::denorm_min()))) {
                    syntax_.fail(document_.expressions.span(expression),
                                 std::format("literal '{}' is not representable as float", value));
                }
            }
        }
        if (expression.kind() == ExpressionKind::binary) {
            validate_expression_type(document_.expressions.left(expression), type);
            validate_expression_type(document_.expressions.right(expression), type);
        }
    }

    auto parse_scalar_type(FormId const form) const -> lispb::LanguageKeyword {
        auto const type{syntax_.bare_form(form, "expected concrete type")};
        if (auto const parsed{syntax_.keyword(type)}; parsed && is_kernel_scalar_type(*parsed)) {
            return *parsed;
        }
        syntax_.fail(form, std::format("unsupported concrete type '{}'", syntax_.text(type)));
    }

    auto parse_type_set(FormId const form) const -> TypeSetId {
        syntax_.require_count(form, 3, "expected '(type-set name type ...)'", false);
        auto const name{syntax_.bare_form(syntax_.children(form)[1], "expected type-set name")};
        if (!cpp::is_identifier(syntax_.text(name))) {
            syntax_.fail(name, "type-set name must be an identifier");
        }
        auto const result{
            document_.type_sets.add(syntax_.identifier(name), syntax_.token_span(form))};
        auto const count{syntax_.children(form).size()};
        for (std::size_t index{2}; index < count; ++index) {
            auto const type{parse_scalar_type(syntax_.children(form)[index])};
            if (std::ranges::contains(document_.type_sets.types(result), type)) {
                syntax_.fail(
                    syntax_.children(form)[index],
                    std::format("duplicate concrete type '{}'", to_serialized_string(type)));
            }
            document_.type_sets.append_types(result, type);
        }
        return result;
    }

    void validate_output_path(std::filesystem::path const& path, SourceSpan const& span) const {
        auto const escapes{std::ranges::any_of(path.lexically_normal(),
                                               [](auto const& part) { return part == ".."; })};
        if (path.empty() || path.is_absolute() || path.has_root_path() || escapes) {
            syntax_.fail(span, "generated output paths must remain inside the output root");
        }
    }

    auto parse_emission(FormId const form) const -> EmissionId {
        auto const result{document_.emissions.add(syntax_.token_span(form))};
        std::set<LanguageKeyword> fields;
        auto const count{syntax_.children(form).size()};
        for (std::size_t index{1}; index < count; ++index) {
            auto const field{syntax_.children(form)[index]};
            auto const field_kind{syntax_.head_keyword(field)};
            if (!field_kind && syntax_.head_symbol(field).value == 0) {
                syntax_.fail(field, "expected emission field form");
            }
            if (field_kind && !fields.insert(*field_kind).second) {
                syntax_.fail(field,
                             std::format("duplicate emission field '{}'", syntax_.head(field)));
            }
            syntax_.require_count(field, 2, "expected single-value emission field");
            if (!field_kind || !is_kernel_emission_field(*field_kind)) {
                syntax_.fail(field,
                             std::format("unknown emission field '{}'", syntax_.head(field)));
            }
            auto const value{syntax_.child(field, 1)};
            switch (*field_kind) {
                case LanguageKeyword::header:
                    document_.emissions.header(result) =
                        syntax_.quoted_string(value, "expected header path string");
                    break;
                case LanguageKeyword::source:
                    document_.emissions.source(result) =
                        syntax_.quoted_string(value, "expected source path string");
                    break;
                case LanguageKeyword::tests:
                    document_.emissions.tests(result) =
                        syntax_.quoted_string(value, "expected test path string");
                    break;
                case LanguageKeyword::header_include:
                    document_.emissions.header_include(result) =
                        syntax_.quoted_string(value, "expected header include string");
                    break;
                case LanguageKeyword::namespace_: {
                    auto const name{syntax_.bare_form(value, "expected C++ namespace")};
                    document_.emissions.cpp_namespace(result) = syntax_.identifier(name);
                    if (!is_qualified_identifier_spelling(syntax_.text(name), cpp::is_identifier)) {
                        syntax_.fail(name, "namespace must be a qualified C++ identifier");
                    }
                    break;
                }
                default:
                    std::unreachable();
            }
        }
        if (document_.emissions.header(result).value == 0 ||
            document_.emissions.source(result).value == 0 ||
            document_.strings.view(document_.emissions.header_include(result)).empty() ||
            document_.emissions.cpp_namespace(result).value == 0) {
            syntax_.fail(form, "emit requires header, source, header-include, and namespace");
        }
        validate_output_path(document_.strings.view(document_.emissions.header(result)),
                             document_.emissions.span(result));
        validate_output_path(document_.strings.view(document_.emissions.source(result)),
                             document_.emissions.span(result));
        if (document_.emissions.tests(result)) {
            validate_output_path(document_.strings.view(*document_.emissions.tests(result)),
                                 document_.emissions.span(result));
        }
        return result;
    }

    auto parse_module(FormId const form) const -> ModuleId {
        if (syntax_.head_keyword(form) != LanguageKeyword::kernel_module ||
            syntax_.children(form).size() < 2) {
            syntax_.fail(form, "expected '(kernel-module name ...)'");
        }
        auto const name{
            syntax_.bare_form(syntax_.children(form)[1], "expected kernel module name")};
        if (!cpp::is_identifier(syntax_.text(name))) {
            syntax_.fail(name, "kernel module name must be an identifier");
        }
        auto const result{
            document_.modules.add(syntax_.identifier(name), syntax_.token_span(form))};
        std::set<lispb::StringId> type_sets;
        std::set<lispb::StringId> operation_names;
        auto const field_count{syntax_.children(form).size()};
        for (std::size_t index{2}; index < field_count; ++index) {
            auto const field{syntax_.children(form)[index]};
            if (syntax_.head_keyword(field) == LanguageKeyword::type_set) {
                auto type_set{parse_type_set(field)};
                if (!type_sets.insert(document_.type_sets.name(type_set)).second) {
                    syntax_.fail(
                        document_.type_sets.span(type_set),
                        std::format("duplicate type-set '{}'",
                                    document_.strings.view(document_.type_sets.name(type_set))));
                }
                document_.modules.append_type_sets(result, type_set);
            }
        }
        for (std::size_t index{2}; index < field_count; ++index) {
            auto const field{syntax_.children(form)[index]};
            auto const kind{syntax_.head_keyword(field)};
            if (kind == LanguageKeyword::type_set) {
                continue;
            }
            if (kind && is_kernel_operation(*kind)) {
                auto operation{parse_operation(field, result, *kind)};
                if (!operation_names.insert(document_.operations.name(operation)).second) {
                    syntax_.fail(
                        document_.operations.span(operation),
                        std::format("duplicate operation '{}'",
                                    document_.strings.view(document_.operations.name(operation))));
                }
                document_.modules.append_operations(result, operation);
                continue;
            }
            if (kind == LanguageKeyword::emit) {
                if (document_.modules.emission(result)) {
                    syntax_.fail(field, "duplicate emission");
                }
                document_.modules.emission(result) = parse_emission(field);
                continue;
            }
            if (syntax_.head_symbol(field).value == 0) {
                syntax_.fail(field, "expected kernel module field form");
            }
            syntax_.fail(field,
                         std::format("unknown kernel module field '{}'", syntax_.head(field)));
        }
        if (!document_.modules.emission(result) || document_.modules.type_sets(result).empty() ||
            document_.modules.operations(result).empty()) {
            syntax_.fail(form, "kernel-module requires an emission, type sets, and operations");
        }
        for (auto const operation : document_.modules.operations(result)) {
            auto const operation_types{document_.operations.type_set(operation)};
            for (auto const& type : document_.type_sets.types(operation_types)) {
                validate_expression_type(document_.operations.expression(operation), type);
            }
            for (auto const& variant : document_.operations.variants(operation)) {
                if (document_.variants.kind(variant) != lispb::LanguageKeyword::in_place) {
                    continue;
                }
                auto const target{*document_.variants.target(variant)};
                if (std::ranges::find(document_.operands.storage(target),
                                      lispb::LanguageKeyword::array) ==
                    document_.operands.storage(target).end()) {
                    syntax_.fail(document_.variants.span(variant),
                                 "in-place target must allow array storage");
                }
            }
        }
        document_.modules.expanded_variants(result) =
            document_.expanded_variants.expand(document_, result);
        return result;
    }

    lispb::Syntax& syntax_;
    Document& document_;
    lispb::SourceFileId file_;
    lispb::HandleRange forms_;
};

}

void analyze_declarations(lispb::Syntax& syntax,
                          Document& document,
                          lispb::SourceFileId const file,
                          lispb::HandleRange forms) {
    SemanticAnalyzer{syntax, document, file, forms}.analyze_declarations();
}

}
