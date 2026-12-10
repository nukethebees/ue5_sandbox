#include "parser.h"

#include <codegen/sexpr/evaluator.h>
#include <codegen/sexpr/indices.h>
#include <codegen/sexpr/source_span.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <kernel_codegen/aliasing.h>
#include <kernel_codegen/binary_operator.h>
#include <kernel_codegen/constant_kind.h>
#include <kernel_codegen/document.h>
#include <kernel_codegen/emission_field.h>
#include <kernel_codegen/expression_id.h>
#include <kernel_codegen/expression_kind.h>
#include <kernel_codegen/indices.h>
#include <kernel_codegen/operation_field.h>
#include <kernel_codegen/operation_kind.h>
#include <kernel_codegen/scalar_type.h>
#include <kernel_codegen/storage_kind.h>
#include <kernel_codegen/variant_kind.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/strings.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace kernel_codegen::detail {
namespace {

using lispb::TokenKind;
using lispb::codegen::sexpr::FormId;
using lispb::codegen::sexpr::SourceSpan;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct VariantShape {
    VariantKind kind;
    std::optional<OperandId> target;
    auto operator<=>(VariantShape const&) const = default;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto parse_decimal_literal(std::string_view source) -> std::optional<double> {
    if (source.starts_with('+')) {
        source.remove_prefix(1);
        if (source.starts_with('-')) {
            return std::nullopt;
        }
    }

    double value{};
    auto const end{source.data() + source.size()};
    auto const [position, error]{std::from_chars(source.data(), end, value)};
    if (error != std::errc{} || position != end || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

class Parser {
  public:
    Parser(lispb::codegen::sexpr::Syntax& syntax,
           Document& document,
           lispb::codegen::sexpr::SourceFileId const file,
           lispb::codegen::sexpr::HandleRange const forms)
        : syntax_{syntax}
        , document_{document}
        , file_{file}
        , forms_{forms} {}

    void parse() {
        auto const initial_modules{document_.modules.size()};
        std::set<lispb::StringId> names;
        std::set<std::filesystem::path> output_paths;
        for (std::size_t index{}; index < initial_modules; ++index) {
            auto const module{ModuleId{static_cast<std::uint32_t>(index)}};
            names.insert(document_.modules.name(module));
            auto const emission{*document_.modules.emission(module)};
            output_paths.insert(document_.text(document_.emissions.header(emission)));
            output_paths.insert(document_.text(document_.emissions.source(emission)));
            if (auto const tests{document_.emissions.tests(emission)}) {
                output_paths.insert(document_.text(*tests));
            }
        }

        for (std::uint32_t i{}; i < forms_.count; ++i) {
            auto const form{syntax_.forms(forms_)[i]};
            auto module{parse_module(form)};
            if (!names.insert(document_.modules.name(module)).second) {
                fail(document_.modules.span(module),
                     std::format("duplicate kernel module '{}'",
                                 text(document_.modules.name(module))));
            }
            auto const emission{*document_.modules.emission(module)};
            std::vector<lispb::StringId> paths{document_.emissions.header(emission),
                                               document_.emissions.source(emission)};
            if (document_.emissions.tests(emission)) {
                paths.push_back(*document_.emissions.tests(emission));
            }
            for (auto const output_path : paths) {
                if (!output_paths.insert(document_.text(output_path)).second) {
                    fail(document_.emissions.span(emission),
                         std::format("duplicate generated output path '{}'",
                                     document_.text(output_path)));
                }
            }
        }
        if (document_.modules.size() == initial_modules) {
            fail(syntax_.sources().span(file_, 0, 0),
                 "document must contain at least one kernel-module");
        }
    }
  private:
    [[noreturn]] void fail(SourceSpan const& span, std::string const& message) const {
        syntax_.sources().diagnostics().fail(syntax_.sources(), span, message);
    }

    auto text(lispb::StringId const id) const -> std::string {
        return std::string{syntax_.strings().view(id)};
    }

    auto head(FormId const form, std::string_view const ctx) const -> std::string {
        if (!syntax_.is_list(form) || syntax_.children(form).empty() ||
            !syntax_.is_bare(syntax_.children(form).front())) {
            fail(syntax_.token_span(form), std::format("expected {} form", ctx));
        }
        return std::string{syntax_.text(syntax_.children(form).front())};
    }

    auto atom(FormId const form, std::string_view const message) const -> std::string {
        if (syntax_.is_list(form) || !syntax_.is_bare(form)) {
            fail(syntax_.token_span(form), std::string{message});
        }
        return std::string{syntax_.text(form)};
    }

    auto string_value(FormId const form, std::string_view const message) const -> lispb::StringId {
        if (syntax_.is_list(form) || syntax_.kind(form) != TokenKind::string) {
            fail(syntax_.token_span(form), std::string{message});
        }
        return syntax_.text_id(form);
    }

    void require_size(FormId const form,
                      std::size_t const size,
                      std::string_view const usage) const {
        if (syntax_.children(form).size() != size) {
            fail(syntax_.token_span(form), "expected " + std::string{usage});
        }
    }

    static auto is_identifier(std::string_view const value) -> bool {
        static constexpr std::string_view cpp_keywords[]{
            "alignas",       "alignof",     "and",
            "and_eq",        "asm",         "auto",
            "bitand",        "bitor",       "bool",
            "break",         "case",        "catch",
            "char",          "char8_t",     "char16_t",
            "char32_t",      "class",       "compl",
            "concept",       "const",       "const_cast",
            "consteval",     "constexpr",   "constinit",
            "continue",      "co_await",    "co_return",
            "co_yield",      "decltype",    "default",
            "delete",        "do",          "double",
            "dynamic_cast",  "else",        "enum",
            "explicit",      "export",      "extern",
            "false",         "float",       "for",
            "friend",        "goto",        "if",
            "inline",        "int",         "long",
            "mutable",       "namespace",   "new",
            "noexcept",      "not",         "not_eq",
            "nullptr",       "operator",    "or",
            "or_eq",         "private",     "protected",
            "public",        "register",    "reinterpret_cast",
            "requires",      "return",      "short",
            "signed",        "sizeof",      "static",
            "static_assert", "static_cast", "struct",
            "switch",        "template",    "this",
            "thread_local",  "throw",       "true",
            "try",           "typedef",     "typeid",
            "typename",      "union",       "unsigned",
            "using",         "virtual",     "void",
            "volatile",      "wchar_t",     "while",
            "xor",           "xor_eq",
        };
        if (value.empty() || (std::isalpha(static_cast<unsigned char>(value.front())) == 0 &&
                              value.front() != '_')) {
            return false;
        }
        return std::ranges::find(cpp_keywords, value) == std::end(cpp_keywords) &&
               std::ranges::all_of(value, [](unsigned char const character) {
                   return std::isalnum(character) != 0 || character == '_';
               });
    }

    static auto is_qualified_identifier(std::string_view const value) -> bool {
        std::size_t start{};
        while (true) {
            auto const separator{value.find("::", start)};
            auto const part{value.substr(start, separator - start)};
            if (!is_identifier(part)) {
                return false;
            }
            if (separator == std::string::npos) {
                return true;
            }
            start = separator + 2;
        }
    }

    auto parse_expression(FormId const form,
                          OperationId const owner,
                          std::vector<bool>& used_operands) const -> ExpressionId {
        auto& expressions{document_.expressions};
        auto& evaluator{syntax_.evaluator()};
        if (syntax_.is_computed_number(form)) {
            switch (syntax_.kind(form)) {
                case TokenKind::integer:
                    return expressions.literal(syntax_.literal_integer(form), syntax_.span(form));
                case TokenKind::single:
                    return expressions.literal(static_cast<double>(syntax_.literal_single(form)),
                                               syntax_.span(form));
                case TokenKind::floating:
                    return expressions.literal(syntax_.literal_double(form), syntax_.span(form));
                default:
                    fail(syntax_.span(form), "expected numeric kernel literal");
            }
        }
        if (!syntax_.is_list(form)) {
            auto const value{atom(form, "expected operand reference or numeric literal")};
            if (is_identifier(value)) {
                auto const found{std::ranges::find_if(
                    document_.operations.operands(owner), [&](auto const& operand) {
                        return document_.operands.name(operand) == syntax_.identifier(form);
                    })};
                if (found == document_.operations.operands(owner).end()) {
                    fail(syntax_.token_span(form),
                         std::format("expression references unknown operand '{}'", value));
                }
                auto const index{static_cast<std::uint32_t>(
                    found - document_.operations.operands(owner).begin())};
                used_operands[index] = true;
                return expressions.reference(*found, syntax_.token_span(form));
            }
            if (value.find_first_of(".eE") == std::string_view::npos) {
                std::string_view digits{value};
                auto const negative{digits.starts_with('-')};
                if (negative || digits.starts_with('+')) {
                    digits.remove_prefix(1);
                }
                std::uint64_t magnitude{};
                auto const [end, error]{
                    std::from_chars(digits.data(), digits.data() + digits.size(), magnitude)};
                if (digits.empty() || (digits.size() > 1 && digits.front() == '0') ||
                    error != std::errc{} || end != digits.data() + digits.size()) {
                    fail(syntax_.span(form), "expected a finite decimal literal");
                }
                return expressions.literal(lispb::SignedMagnitude::from_parts(negative, magnitude),
                                           syntax_.span(form));
            }

            if (value.ends_with('f') && value.contains('.')) {
                return expressions.literal(
                    static_cast<double>(evaluator.single(evaluator.evaluate(form))),
                    syntax_.span(form));
            }
            auto const literal{parse_decimal_literal(value)};
            if (!literal) {
                fail(syntax_.token_span(form),
                     std::format("expected operand reference or finite decimal literal, got '{}'",
                                 value));
            }
            return expressions.literal(*literal, syntax_.token_span(form));
        }

        auto const operation{head(form, "expression")};
        if (operation == "constant") {
            require_size(form, 2, "'(constant nan|infinity|negative-infinity)'");
            auto const name{atom(syntax_.children(form)[1], "expected constant name")};
            auto const constant{try_parse_serialized_constant_kind(name)};
            if (!constant) {
                fail(syntax_.token_span(syntax_.children(form)[1]),
                     std::format("unknown constant '{}'", name));
            }
            return expressions.constant(*constant, syntax_.token_span(form));
        }

        require_size(form, 3, "binary expression '(operator lhs rhs)'");
        auto const binary{try_parse_serialized_binary_operator(operation)};
        if (!binary) {
            fail(syntax_.token_span(syntax_.children(form)[0]),
                 std::format("unsupported expression operator '{}'", operation));
        }
        auto const left{parse_expression(syntax_.children(form)[1], owner, used_operands)};
        auto const right{parse_expression(syntax_.children(form)[2], owner, used_operands)};
        return expressions.binary(*binary, left, right, syntax_.token_span(form));
    }

    void parse_operation_expression(OperationId const operation,
                                    lispb::codegen::sexpr::FormId const form) const {
        std::vector<bool> used_operands(document_.operations.operands(operation).size());
        auto& evaluator{syntax_.evaluator()};
        auto const id{evaluator.evaluate(form)};
        using lispb::ValueKind;
        auto& expression{document_.operations.expression(operation)};
        switch (evaluator.kind(id)) {
            case ValueKind::syntax:
                expression = parse_expression(evaluator.quoted(id), operation, used_operands);
                break;
            case ValueKind::integer: {
                auto const integer{evaluator.integer(id)};
                expression = document_.expressions.literal(integer, syntax_.span(form));
                break;
            }
            case ValueKind::single:
            case ValueKind::floating:
                expression =
                    document_.expressions.literal(evaluator.floating(id), syntax_.span(form));
                break;
            case ValueKind::boolean:
            case ValueKind::string:
                fail(syntax_.span(form), "expected numeric value or quoted kernel expression");
        }
        auto const count{document_.operations.operands(operation).size()};
        for (std::size_t index{}; index < count; ++index) {
            if (!used_operands[index]) {
                auto const& operand{document_.operations.operands(operation)[index]};
                fail(document_.operands.span(operand),
                     std::format("unused operand '{}'", text(document_.operands.name(operand))));
            }
        }
    }

    void parse_storage(FormId const form, OperandId const operand) const {
        auto parse_one = [&](FormId const item) {
            auto const& value{atom(item, "expected 'array' or 'scalar'")};
            if (auto const storage{try_parse_serialized_storage_kind(value)}) {
                return *storage;
            }
            fail(syntax_.token_span(item), std::format("unknown operand storage '{}'", value));
        };

        if (syntax_.is_list(form)) {
            if (syntax_.children(form).empty()) {
                fail(syntax_.token_span(form), "operand storage list must not be empty");
            }
            for (auto const& item : syntax_.children(form)) {
                auto const storage{parse_one(item)};
                if (std::ranges::find(document_.operands.storage(operand), storage) !=
                    document_.operands.storage(operand).end()) {
                    fail(syntax_.token_span(item), "duplicate operand storage");
                }
                document_.operands.append_storage(operand, storage);
            }
        } else {
            document_.operands.append_storage(operand, parse_one(form));
        }
    }

    auto parse_variant(FormId const form, OperationId const operation) const -> VariantId {
        auto const& form_head{head(form, "variant")};
        auto const kind{try_parse_serialized_variant_kind(form_head)};
        if (kind == VariantKind::out_of_place) {
            require_size(form, 2, "'(out-of-place public_name)'");
            auto const& public_name{
                atom(syntax_.children(form)[1], "expected public function name")};
            if (!is_identifier(public_name)) {
                fail(syntax_.token_span(syntax_.children(form)[1]),
                     "public function name must be a C++ identifier");
            }
            return document_.variants.add(VariantKind::out_of_place,
                                          syntax_.identifier(syntax_.children(form)[1]),
                                          std::nullopt,
                                          syntax_.token_span(form));
        }
        if (kind == VariantKind::in_place) {
            require_size(form, 3, "'(in-place target public_name)'");
            auto const& target{atom(syntax_.children(form)[1], "expected in-place target")};
            auto const& public_name{
                atom(syntax_.children(form)[2], "expected public function name")};
            if (!is_identifier(public_name)) {
                fail(syntax_.token_span(syntax_.children(form)[2]),
                     "public function name must be a C++ identifier");
            }
            auto const operand{std::ranges::find_if(
                document_.operations.operands(operation), [&](auto const& value) {
                    return document_.operands.name(value) ==
                           syntax_.identifier(syntax_.children(form)[1]);
                })};
            if (operand == document_.operations.operands(operation).end()) {
                fail(syntax_.token_span(form), std::format("unknown in-place target '{}'", target));
            }
            return document_.variants.add(VariantKind::in_place,
                                          syntax_.identifier(syntax_.children(form)[2]),
                                          *operand,
                                          syntax_.token_span(form));
        }
        fail(syntax_.token_span(form), std::format("unknown variant '{}'", form_head));
    }

    auto resolve_type_set(ModuleId const module, FormId const form) const -> TypeSetId {
        auto const name{atom(form, "expected type-set name")};
        auto const found{
            std::ranges::find_if(document_.modules.type_sets(module), [&](auto const& type_set) {
                return document_.type_sets.name(type_set) == syntax_.identifier(form);
            })};
        if (found == document_.modules.type_sets(module).end()) {
            fail(syntax_.token_span(form), std::format("unknown type-set '{}'", name));
        }
        return *found;
    }

    auto parse_operation(FormId const form, ModuleId const module) const -> OperationId {
        auto const form_head{head(form, "map or component-map")};
        auto const kind{try_parse_serialized_operation_kind(form_head)};
        if (!kind || syntax_.children(form).size() < 2) {
            fail(syntax_.token_span(form), "expected '(map|component-map name ...)'");
        }
        auto const is_component_map{*kind == OperationKind::component_map};
        auto const& name{atom(syntax_.children(form)[1], "expected map name")};
        if (!is_identifier(name)) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "map name must be a C++ identifier");
        }

        auto const result{document_.operations.add(
            *kind, syntax_.identifier(syntax_.children(form)[1]), syntax_.token_span(form))};
        std::vector<lispb::StringId> fields;
        std::set<lispb::StringId> operand_names;
        std::optional<lispb::codegen::sexpr::FormId> expression_form;
        std::optional<lispb::codegen::sexpr::FormId> variants_form;
        for (std::size_t index{2}; index < syntax_.children(form).size(); ++index) {
            auto const field{syntax_.children(form)[index]};
            auto const& field_name{head(field, "map field")};
            auto const field_kind{try_parse_serialized_operation_field(field_name)};
            if (field_kind == OperationField::operand ||
                field_kind == OperationField::component_operand) {
                if (field_kind == OperationField::component_operand && !is_component_map) {
                    fail(syntax_.token_span(field),
                         "component-operand is valid only in component-map");
                }
                require_size(field, 3, "'(operand name storage)'");
                auto operand_name{atom(syntax_.children(field)[1], "expected operand name")};
                if (!is_identifier(operand_name)) {
                    fail(syntax_.token_span(syntax_.children(field)[1]),
                         "operand name must be a C++ identifier");
                }
                if (!operand_names.insert(syntax_.identifier(syntax_.children(field)[1])).second) {
                    fail(syntax_.token_span(syntax_.children(field)[1]),
                         std::format("duplicate operand '{}'", operand_name));
                }
                auto const operand{
                    document_.operands.add(syntax_.identifier(syntax_.children(field)[1]),
                                           syntax_.token_span(field),
                                           field_kind == OperationField::component_operand)};
                parse_storage(syntax_.children(field)[2], operand);
                document_.operations.append_operands(result, operand);
                continue;
            }
            auto const field_id{syntax_.identifier(syntax_.children(field).front())};
            if (std::ranges::contains(fields, field_id)) {
                fail(syntax_.token_span(field),
                     std::format("duplicate map field '{}'", field_name));
            }
            fields.push_back(field_id);
            if (field_kind == OperationField::components) {
                if (!is_component_map || syntax_.children(field).size() < 3) {
                    fail(syntax_.token_span(field),
                         "component-map requires at least two component names");
                }
                std::set<lispb::StringId> components;
                for (std::size_t component_index{1};
                     component_index < syntax_.children(field).size();
                     ++component_index) {
                    auto component{
                        atom(syntax_.children(field)[component_index], "expected component name")};
                    if (!is_identifier(component) ||
                        !components
                             .insert(syntax_.identifier(syntax_.children(field)[component_index]))
                             .second) {
                        fail(syntax_.token_span(syntax_.children(field)[component_index]),
                             "component names must be unique C++ identifiers");
                    }
                    document_.operations.append_components(
                        result, syntax_.identifier(syntax_.children(field)[component_index]));
                }
            } else if (field_kind == OperationField::types) {
                require_size(field, 2, "'(types type_set)'");
                document_.operations.type_set(result) =
                    resolve_type_set(module, syntax_.children(field)[1]);
            } else if (field_kind == OperationField::output) {
                require_size(field, 2, "'(output name)'");
                static_cast<void>(atom(syntax_.children(field)[1], "expected output name"));
                document_.operations.output(result) =
                    syntax_.identifier(syntax_.children(field)[1]);
                if (!is_identifier(text(document_.operations.output(result)))) {
                    fail(syntax_.token_span(syntax_.children(field)[1]),
                         "output name must be a C++ identifier");
                }
            } else if (field_kind == OperationField::expression) {
                require_size(field, 2, "'(expression expression)'");
                expression_form = syntax_.children(field)[1];
            } else if (field_kind == OperationField::variants) {
                if (syntax_.children(field).size() < 2) {
                    fail(syntax_.token_span(field), "variants must not be empty");
                }
                variants_form = field;
            } else if (field_kind == OperationField::aliasing) {
                require_size(field, 2, "'(aliasing output-disjoint|pairwise-disjoint)'");
                auto const& policy{atom(syntax_.children(field)[1], "expected aliasing policy")};
                auto const aliasing{try_parse_serialized_aliasing(policy)};
                if (!aliasing) {
                    fail(syntax_.token_span(syntax_.children(field)[1]),
                         std::format("unknown aliasing policy '{}'", policy));
                }
                document_.operations.aliasing(result) = *aliasing;
            } else {
                fail(syntax_.token_span(field), std::format("unknown map field '{}'", field_name));
            }
        }

        if (document_.operations.type_set(result).value == 0xffffffff ||
            document_.operations.output(result).value == 0 ||
            document_.operations.operands(result).empty() || !variants_form || !expression_form) {
            fail(syntax_.token_span(form),
                 "map requires types, operands, output, expression, and variants");
        }
        if (is_component_map &&
            (document_.operations.components(result).empty() ||
             std::ranges::none_of(document_.operations.operands(result), [&](auto const operand) {
                 return document_.operands.is_component(operand);
             }))) {
            fail(syntax_.token_span(form),
                 "component-map requires components and at least one component-operand");
        }
        if (operand_names.contains(document_.operations.output(result))) {
            fail(syntax_.token_span(form), "output name must differ from operand names");
        }

        parse_operation_expression(result, *expression_form);
        auto const variants{*variants_form};
        auto const variant_count{syntax_.children(variants).size()};
        for (std::size_t index{1}; index < variant_count; ++index) {
            document_.operations.append_variants(
                result, parse_variant(syntax_.children(variants)[index], result));
        }

        std::set<VariantShape> variant_shapes;
        for (auto const& variant : document_.operations.variants(result)) {
            if (!variant_shapes
                     .insert({document_.variants.kind(variant), document_.variants.target(variant)})
                     .second) {
                auto const shape{document_.variants.kind(variant) == VariantKind::out_of_place
                                     ? std::string{"out-of-place"}
                                     : "in-place:" + text(document_.operands.name(
                                                         *document_.variants.target(variant)))};
                fail(document_.variants.span(variant),
                     std::format("duplicate generated variant '{}'", shape));
            }
            if (document_.variants.kind(variant) == VariantKind::out_of_place) {
                auto const has_array_operand{std::ranges::any_of(
                    document_.operations.operands(result), [&](auto const operand) {
                        return std::ranges::find(document_.operands.storage(operand),
                                                 StorageKind::array) !=
                               document_.operands.storage(operand).end();
                    })};
                if (!has_array_operand) {
                    fail(document_.variants.span(variant),
                         "out-of-place map must allow at least one array operand");
                }
            } else if (is_component_map) {
                if (!document_.operands.is_component(*document_.variants.target(variant))) {
                    fail(document_.variants.span(variant),
                         "component-map in-place target must be a component-operand");
                }
            }
        }
        return result;
    }

    void validate_expression_type(ExpressionId const expression, ScalarType const type) const {
        if (expression.kind() == ExpressionKind::constant &&
            (type == ScalarType::int32 || type == ScalarType::uint32)) {
            fail(document_.expressions.span(expression),
                 std::format("constant is not supported by integral concrete type '{}'",
                             to_serialized_string(type)));
        }
        if (expression.kind() == ExpressionKind::integer) {
            auto const integer{document_.expressions.integer(expression)};
            if ((type == ScalarType::int32 &&
                 (integer < std::numeric_limits<std::int32_t>::min() ||
                  integer > std::numeric_limits<std::int32_t>::max())) ||
                (type == ScalarType::uint32 &&
                 (integer.negative || integer > std::numeric_limits<std::uint32_t>::max()))) {
                fail(document_.expressions.span(expression),
                     std::format("literal '{}' is not representable as {}",
                                 lispb::to_string(integer),
                                 to_serialized_string(type)));
            }
        }
        if (expression.kind() == ExpressionKind::literal) {
            auto const value{document_.expressions.number(expression)};
            if (type == ScalarType::int32) {
                if (std::trunc(value) != value ||
                    value < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
                    value > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
                    fail(document_.expressions.span(expression),
                         std::format("literal '{}' is not representable as int32", value));
                }
            } else if (type == ScalarType::uint32) {
                if (std::trunc(value) != value || value < 0.0 ||
                    value > static_cast<double>(std::numeric_limits<std::uint32_t>::max())) {
                    fail(document_.expressions.span(expression),
                         std::format("literal '{}' is not representable as uint32", value));
                }
            } else if (type == ScalarType::float32) {
                auto const magnitude{std::abs(value)};
                if (magnitude > static_cast<double>(std::numeric_limits<float>::max()) ||
                    (magnitude != 0.0 &&
                     magnitude < static_cast<double>(std::numeric_limits<float>::denorm_min()))) {
                    fail(document_.expressions.span(expression),
                         std::format("literal '{}' is not representable as float", value));
                }
            }
        }
        if (expression.kind() == ExpressionKind::binary) {
            validate_expression_type(document_.expressions.left(expression), type);
            validate_expression_type(document_.expressions.right(expression), type);
        }
    }

    auto parse_scalar_type(FormId const form) const -> ScalarType {
        auto const type{atom(form, "expected concrete type")};
        if (auto const parsed{try_parse_serialized_scalar_type(type)}) {
            return *parsed;
        }
        fail(syntax_.token_span(form), std::format("unsupported concrete type '{}'", type));
    }

    auto parse_type_set(FormId const form) const -> TypeSetId {
        if (head(form, "type-set") != "type-set" || syntax_.children(form).size() < 3) {
            fail(syntax_.token_span(form), "expected '(type-set name type ...)'");
        }
        auto const& name{atom(syntax_.children(form)[1], "expected type-set name")};
        if (!is_identifier(name)) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "type-set name must be an identifier");
        }
        auto const result{document_.type_sets.add(syntax_.identifier(syntax_.children(form)[1]),
                                                  syntax_.token_span(form))};
        for (std::size_t index{2}; index < syntax_.children(form).size(); ++index) {
            auto const type{parse_scalar_type(syntax_.children(form)[index])};
            if (std::ranges::contains(document_.type_sets.types(result), type)) {
                fail(syntax_.token_span(syntax_.children(form)[index]),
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
            fail(span, "generated output paths must remain inside the output root");
        }
    }

    auto parse_emission(FormId const form) const -> EmissionId {
        auto const result{document_.emissions.add(syntax_.token_span(form))};
        std::vector<lispb::StringId> fields;
        for (std::size_t index{1}; index < syntax_.children(form).size(); ++index) {
            auto const field{syntax_.children(form)[index]};
            auto const& field_name{head(field, "emission field")};
            auto const field_id{syntax_.identifier(syntax_.children(field).front())};
            if (std::ranges::contains(fields, field_id)) {
                fail(syntax_.token_span(field),
                     std::format("duplicate emission field '{}'", field_name));
            }
            fields.push_back(field_id);
            require_size(field, 2, "single-value emission field");
            auto const field_kind{try_parse_serialized_emission_field(field_name)};
            if (field_kind == EmissionField::header) {
                document_.emissions.header(result) =
                    string_value(syntax_.children(field)[1], "expected header path string");
            } else if (field_kind == EmissionField::source) {
                document_.emissions.source(result) =
                    string_value(syntax_.children(field)[1], "expected source path string");
            } else if (field_kind == EmissionField::tests) {
                document_.emissions.tests(result) =
                    string_value(syntax_.children(field)[1], "expected test path string");
            } else if (field_kind == EmissionField::header_include) {
                document_.emissions.header_include(result) =
                    string_value(syntax_.children(field)[1], "expected header include string");
            } else if (field_kind == EmissionField::namespace_) {
                static_cast<void>(atom(syntax_.children(field)[1], "expected C++ namespace"));
                document_.emissions.cpp_namespace(result) =
                    syntax_.identifier(syntax_.children(field)[1]);
                if (!is_qualified_identifier(text(document_.emissions.cpp_namespace(result)))) {
                    fail(syntax_.token_span(syntax_.children(field)[1]),
                         "namespace must be a qualified C++ identifier");
                }
            } else {
                fail(syntax_.token_span(field),
                     std::format("unknown emission field '{}'", field_name));
            }
        }
        if (document_.emissions.header(result).value == 0 ||
            document_.emissions.source(result).value == 0 ||
            document_.strings.view(document_.emissions.header_include(result)).empty() ||
            document_.emissions.cpp_namespace(result).value == 0) {
            fail(syntax_.token_span(form),
                 "emit requires header, source, header-include, and namespace");
        }
        validate_output_path(document_.text(document_.emissions.header(result)),
                             document_.emissions.span(result));
        validate_output_path(document_.text(document_.emissions.source(result)),
                             document_.emissions.span(result));
        if (document_.emissions.tests(result)) {
            validate_output_path(document_.text(*document_.emissions.tests(result)),
                                 document_.emissions.span(result));
        }
        return result;
    }

    auto parse_module(FormId const form) const -> ModuleId {
        if (head(form, "kernel-module") != "kernel-module" || syntax_.children(form).size() < 2) {
            fail(syntax_.token_span(form), "expected '(kernel-module name ...)'");
        }
        auto const& name{atom(syntax_.children(form)[1], "expected kernel module name")};
        if (!is_identifier(name)) {
            fail(syntax_.token_span(syntax_.children(form)[1]),
                 "kernel module name must be an identifier");
        }
        auto const result{document_.modules.add(syntax_.identifier(syntax_.children(form)[1]),
                                                syntax_.token_span(form))};
        std::set<lispb::StringId> type_sets;
        std::set<lispb::StringId> operation_names;
        auto const field_count{syntax_.children(form).size()};
        for (std::size_t index{2}; index < field_count; ++index) {
            auto const field{syntax_.children(form)[index]};
            if (head(field, "kernel module field") == "type-set") {
                auto type_set{parse_type_set(field)};
                if (!type_sets.insert(document_.type_sets.name(type_set)).second) {
                    fail(document_.type_sets.span(type_set),
                         std::format("duplicate type-set '{}'",
                                     text(document_.type_sets.name(type_set))));
                }
                document_.modules.append_type_sets(result, type_set);
            }
        }
        for (std::size_t index{2}; index < syntax_.children(form).size(); ++index) {
            auto const field{syntax_.children(form)[index]};
            auto const& field_name{head(field, "kernel module field")};
            if (field_name == "type-set") {
                continue;
            }
            if (try_parse_serialized_operation_kind(field_name).has_value()) {
                auto operation{parse_operation(field, result)};
                if (!operation_names.insert(document_.operations.name(operation)).second) {
                    fail(document_.operations.span(operation),
                         std::format("duplicate operation '{}'",
                                     text(document_.operations.name(operation))));
                }
                document_.modules.append_operations(result, operation);
                continue;
            }
            if (field_name == "emit") {
                if (document_.modules.emission(result)) {
                    fail(syntax_.token_span(field), "duplicate emission");
                }
                document_.modules.emission(result) = parse_emission(field);
                continue;
            }
            fail(syntax_.token_span(field),
                 std::format("unknown kernel module field '{}'", field_name));
        }
        if (!document_.modules.emission(result) || document_.modules.type_sets(result).empty() ||
            document_.modules.operations(result).empty()) {
            fail(syntax_.token_span(form),
                 "kernel-module requires an emission, type sets, and operations");
        }
        for (auto const operation : document_.modules.operations(result)) {
            auto const operation_types{document_.operations.type_set(operation)};
            for (auto const& type : document_.type_sets.types(operation_types)) {
                validate_expression_type(document_.operations.expression(operation), type);
            }
            for (auto const& variant : document_.operations.variants(operation)) {
                if (document_.variants.kind(variant) != VariantKind::in_place) {
                    continue;
                }
                auto const target{*document_.variants.target(variant)};
                if (std::ranges::find(document_.operands.storage(target), StorageKind::array) ==
                    document_.operands.storage(target).end()) {
                    fail(document_.variants.span(variant),
                         "in-place target must allow array storage");
                }
            }
        }
        document_.modules.expanded_variants(result) =
            document_.expanded_variants.expand(document_, result);
        return result;
    }

    lispb::codegen::sexpr::Syntax& syntax_;
    Document& document_;
    lispb::codegen::sexpr::SourceFileId file_;
    lispb::codegen::sexpr::HandleRange forms_;
};

}

void parse(lispb::codegen::sexpr::Syntax& syntax,
           Document& document,
           lispb::codegen::sexpr::SourceFileId const file,
           lispb::codegen::sexpr::HandleRange forms) {
    Parser{syntax, document, file, forms}.parse();
}

}
