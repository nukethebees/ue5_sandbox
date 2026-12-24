#include "interpreter.h"

#include "property.h"
#include "semantic_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/module_lookups.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>
#include <lispb/value_id.h>

#include <cassert>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace lispb {
static auto type_kind(LanguageKeyword keyword) -> TypeKind {
    switch (keyword) {
        case LanguageKeyword::FloatingPoint:
            return TypeKind::FloatingPointScalar;
        case LanguageKeyword::Enum:
            return TypeKind::Enumeration;
        case LanguageKeyword::IntegerScalar:
            return TypeKind::IntegerScalar;
        case LanguageKeyword::Record:
        case LanguageKeyword::PackedRecord:
            return TypeKind::Record;
        case LanguageKeyword::Table:
            return TypeKind::Table;
        case LanguageKeyword::TaggedUnion:
            return TypeKind::TaggedUnion;
        case LanguageKeyword::EnumArray:
            return TypeKind::EnumArray;
        default:
            std::unreachable();
    }
}

Interpreter::Interpreter(Diagnostics& diagnostics,
                         Tokens const& tokens,
                         Forms const& forms,
                         ModuleLookups const& module_lookups)
    : diagnostics_{diagnostics}
    , tokens_{tokens}
    , forms_{forms}
    , module_lookups_{module_lookups} {}

auto Interpreter::run(std::span<FormSpan const> root_form_spans) -> DiagnosticId {
    using Result = DiagnosticId;

    exprs.add_macros(module_lookups_);

    auto const declaration_count{module_lookups_.declaration_count()};
    definitions_.resize(declaration_count);
    for (std::size_t row{}; row < declaration_count; ++row) {
        if (module_lookups_.declaration_kind(row) == LanguageKeyword::Definition) {
            RETURN_IF_ERROR(resolve(row));
        }
    }

    graph.register_type(TypeKind::Boolean, diagnostics_.strings().intern("bool"));
    graph.register_type(TypeKind::Macro, diagnostics_.strings().intern("macro"));
    graph.register_type(TypeKind::ExportCpp, diagnostics_.strings().intern("export-cpp"));
    graph.register_type(TypeKind::ExportS7, diagnostics_.strings().intern("export-s7"));

    SemanticAnalyzer analysis{*this};
    declaration_types_.resize(declaration_count);
    for (std::size_t row{}; row < declaration_count; ++row) {
        auto const word{module_lookups_.declaration_kind(row)};
        if (!is_type_declaration(word)) {
            continue;
        }

        if (word == LanguageKeyword::TaggedUnion) {
            auto const name{analysis.tag_name(module_lookups_.declaration_form(row))};
            RETURN_IF_ERROR(name);
            graph.register_tag(*name);
        }

        declaration_types_[row] = graph.register_type(type_kind(word), module_lookups_.name(row));
    }

    for (std::size_t row{}; row < declaration_count; ++row) {
        if (!declaration_types_[row]) {
            continue;
        }

        analysis.module_ = module_lookups_.owner_module(row);
        auto const type{*declaration_types_[row]};
        RETURN_IF_ERROR(eval(module_lookups_.declaration_form(row), &analysis, type));
    }

    RETURN_IF_ERROR(analysis.finalize());

    auto const module_count{root_form_spans.size()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        analysis.module_ = ModuleId{module_index};
        for (auto form : forms_.ids(root_form_spans[module_index])) {
            auto const word{forms_.head_keyword(tokens_, form)};
            assert(word);
            switch (*word) {
                case LanguageKeyword::ExportS7:
                    RETURN_IF_ERROR(analysis.analyze_s7(form, exports));
                    exprs.add_export_s7(form);
                    break;
                case LanguageKeyword::ExportCpp:
                    for (auto child : forms_.children(form).subspan(1)) {
                        auto const head{forms_.head_keyword(tokens_, child)};
                        if (!head) {
                            return unexpected_child(diagnostics_, tokens_, forms_, child);
                        }

                        switch (*head) {
                            case LanguageKeyword::Map:
                                RETURN_IF_ERROR(analysis.analyze_map(child));
                                break;
                            case LanguageKeyword::Header:
                                RETURN_IF_ERROR(analysis.analyze_header(child));
                                break;
                            case LanguageKeyword::Post:
                                RETURN_IF_ERROR(analysis.analyze_post(child));
                                break;
                            default:
                                return unexpected_child(diagnostics_, tokens_, forms_, child);
                        }
                    }

                    exprs.add_export_cpp(form);
                    break;
                default:
                    break;
            }
        }
    }

    return {};
}

auto Interpreter::resolve(std::size_t row) -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    auto& definition{definitions_[row]};
    auto const declaration{module_lookups_.declaration_form(row)};
    auto const expression{forms_.children(declaration)[2]};
    if (definition.state == DefinitionState::resolving) {
        return err<Result>(diagnostics_.add<DiagnosticKind::CyclicDefinition>(
            forms_.span(tokens_, expression),
            diagnostics_.strings().view(module_lookups_.name(row))));
    }

    if (definition.state == DefinitionState::pending) {
        definition.state = DefinitionState::resolving;

        auto evaluate_result{eval(expression)};
        if (!evaluate_result) {
            definition.state = DefinitionState::pending;

            return err<Result>(evaluate_result.error());
        }

        definition.value = *evaluate_result;
        definition.state = DefinitionState::resolved;
    }

    return ok<Result>(definition.value);
}

auto Interpreter::append(ValueKind kind, FormId origin, std::size_t index) -> ValueId {
    auto& origins{origins_[static_cast<std::size_t>(kind)]};
    assert(origins.size() == index);

    origins.push_back(origin);
    return ValueId{static_cast<std::uint32_t>(index), kind};
}

auto Interpreter::origin(ValueId id) const -> FormId {
    assert(id.kind() <= ValueKind::Syntax);
    if (id.kind() == ValueKind::Syntax) {
        return FormId::from_raw(id.index());
    }

    return origins_[static_cast<std::size_t>(id.kind())][id.index()];
}

auto Interpreter::integer(ValueId id) const -> SignedMagnitude {
    assert(id.kind() == ValueKind::Integer);
    return integers_[id.index()];
}

auto Interpreter::is_float(ValueId id) const -> bool {
    return id.kind() == ValueKind::Float32 || id.kind() == ValueKind::Float64;
}

auto Interpreter::float32(ValueId id) const -> float {
    assert(id.kind() == ValueKind::Float32);
    return float32_values_[id.index()];
}

auto Interpreter::float64(ValueId id) const -> double {
    assert(id.kind() == ValueKind::Float64);
    return float64_values_[id.index()];
}

auto Interpreter::float_as_double(ValueId id) const -> double {
    return id.kind() == ValueKind::Float32 ? static_cast<double>(float32(id)) : float64(id);
}

auto Interpreter::boolean(ValueId id) const -> bool {
    assert(id.kind() == ValueKind::Boolean);
    return booleans_[id.index()] != 0;
}

auto Interpreter::string(ValueId id) const -> StringId {
    assert(id.kind() == ValueKind::String);
    return strings_[id.index()];
}

auto Interpreter::quoted(ValueId id) const -> FormId {
    assert(id.kind() == ValueKind::Syntax);
    return forms_.children(origin(id))[1];
}

auto Interpreter::integer(FormId form, std::string_view purpose) -> ErrorOr<SignedMagnitude> {
    using Result = ErrorOr<SignedMagnitude>;

    auto id_result{eval(form)};
    RETURN_IF_ERROR(id_result);
    auto id = *id_result;
    if (id.kind() == ValueKind::Float32) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedIntegerGotFloat32>(
            forms_.span(tokens_, form), purpose, float32(id)));
    }

    if (id.kind() == ValueKind::Float64) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedIntegerGotFloat64>(
            forms_.span(tokens_, form), purpose, float64(id)));
    }

    if (id.kind() != ValueKind::Integer) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAnIntegerGot>(
            forms_.span(tokens_, form), purpose, spelling(id)));
    }

    return ok<Result>(integer(id));
}

auto Interpreter::spelling(ValueId id) const -> std::string {
    switch (id.kind()) {
        case ValueKind::Boolean:
            return boolean(id) ? "true" : "false";
        case ValueKind::String:
            return "string";
        case ValueKind::Syntax:
            return "quoted syntax";
        case ValueKind::Type:
            return "type";
        case ValueKind::Integer:
            return to_string(integer(id));
        case ValueKind::Float32:
            return format_float_literal(float32(id));
        case ValueKind::Float64:
            return format_float_literal(float64(id));
    }

    std::unreachable();
}

auto Interpreter::eval(FormId form, SemanticAnalyzer* analyzer, std::optional<TypeId> declared_type)
    -> ErrorOr<ValueId> {
    using Result = ErrorOr<ValueId>;

    assert(!analyzer || declared_type);

    auto store_integer = [&](SignedMagnitude n) {
        integers_.push_back(n);
        return append(ValueKind::Integer, form, integers_.size() - 1);
    };

    auto store_float32 = [&](float n) {
        float32_values_.push_back(n);
        return append(ValueKind::Float32, form, float32_values_.size() - 1);
    };

    auto store_float64 = [&](double n) {
        float64_values_.push_back(n);
        return append(ValueKind::Float64, form, float64_values_.size() - 1);
    };

    switch (form.kind()) {
        case FormKind::String:
            strings_.push_back(tokens_.text_id(forms_.token(form)));
            return ok<Result>(append(ValueKind::String, form, strings_.size() - 1));
        case FormKind::Boolean:
            booleans_.push_back(static_cast<std::uint8_t>(tokens_.payload(forms_.token(form))));
            return ok<Result>(append(ValueKind::Boolean, form, booleans_.size() - 1));
        case FormKind::Integer:
            return ok<Result>(store_integer(tokens_.literal_integer(forms_.token(form))));
        case FormKind::Float32:
            return ok<Result>(store_float32(tokens_.literal_float32(forms_.token(form))));
        case FormKind::Float64:
            return ok<Result>(store_float64(tokens_.literal_float64(forms_.token(form))));
        case FormKind::Symbol: {
            auto const token{forms_.token(form)};
            auto const name{tokens_.text_id(token)};
            ModuleId const module{tokens_.span(token).file};
            auto const row{module_lookups_.lookup(tokens_, module, name)};
            if (row && module_lookups_.declaration_kind(*row) == LanguageKeyword::Definition) {
                return resolve(*row);
            }

            return err<Result>(diagnostics_.add<DiagnosticKind::UnboundSymbol>(
                forms_.span(tokens_, form), tokens_.text(diagnostics_.strings(), token)));
        }
        case FormKind::RawLiteral:
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedANumericLiteral>(
                forms_.span(tokens_, form)));
        case FormKind::List:
            break;
    }

    auto unknown_form = [&] {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(forms_.span(tokens_, form)));
    };
    auto const operation{forms_.head_keyword(tokens_, form)};
    if (!operation) {
        return unknown_form();
    }

    auto const op{*operation};
    auto const declaration{is_type_declaration(op)};
    if (declaration && !analyzer) {
        return unknown_form();
    }

    auto const children{forms_.children(form)};
    switch (op) {
        case LanguageKeyword::Enum:
            RETURN_IF_ERROR(analyzer->analyze_enum(
                *declared_type, form, *declared_type, graph.enums().enumerator_name.size()));
            break;
        case LanguageKeyword::EnumArray:
            assert(graph.enum_arrays().index_type.size() == declared_type->enum_array().value());
            assert(graph.enum_arrays().value_type.size() == declared_type->enum_array().value());
            RETURN_IF_ERROR(analyzer->analyze_enum_array(form));
            break;
        case LanguageKeyword::FloatingPoint:
            RETURN_IF_ERROR(analyzer->analyze_floating_point(*declared_type, form));
            break;
        case LanguageKeyword::IntegerScalar:
            RETURN_IF_ERROR(analyzer->analyze_integer_scalar(*declared_type, form));
            break;
        case LanguageKeyword::Record:
        case LanguageKeyword::PackedRecord:
            RETURN_IF_ERROR(analyzer->analyze_record(
                *declared_type, form, op == LanguageKeyword::PackedRecord));
            break;
        case LanguageKeyword::TaggedUnion:
            RETURN_IF_ERROR(analyzer->analyze_tagged_union(*declared_type, form));
            break;
        case LanguageKeyword::Table:
            RETURN_IF_ERROR(analyzer->analyze_soa(*declared_type, form));
            break;
        case LanguageKeyword::Splice:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::SpliceRequiresASiblingExpansionContext>(
                    forms_.span(tokens_, form)));
        case LanguageKeyword::Quote:
            if (children.size() != 2) {
                return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                    forms_.span(tokens_, form)));
            }

            return ok<Result>(ValueId{form.raw_value(), ValueKind::Syntax});
        case LanguageKeyword::Unquote:
            return err<Result>(diagnostics_.add<DiagnosticKind::UnquoteOutsideQuasiquote>(
                forms_.span(tokens_, form)));
        case LanguageKeyword::UnquoteSplicing:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresAQuasiquotedList>(
                    forms_.span(tokens_, form)));
        case LanguageKeyword::Add:
        case LanguageKeyword::Subtract:
        case LanguageKeyword::Multiply:
        case LanguageKeyword::Divide:
            break;
        default:
            return unknown_form();
    }

    if (declaration) {
        return ok<Result>(ValueId{declared_type->raw_value(), ValueKind::Type});
    }

    auto incompatible = [&](ValueId rhs) -> FailureId {
        auto const span{forms_.span(tokens_, origin(rhs))};

        switch (rhs.kind()) {
            case ValueKind::Integer:
                return diagnostics_.add<DiagnosticKind::IncompatibleIntegerOperand>(
                    span, integer(rhs), op);
            case ValueKind::Float32:
                return diagnostics_.add<DiagnosticKind::IncompatibleFloat32Operand>(
                    span, float32(rhs), op);
            case ValueKind::Float64:
                return diagnostics_.add<DiagnosticKind::IncompatibleFloat64Operand>(
                    span, float64(rhs), op);
            default:
                return diagnostics_.add<DiagnosticKind::IncompatibleOperand>(
                    span, spelling(rhs), op);
        }
    };

    auto const operands{children.subspan(1)};
    if ((op == LanguageKeyword::Subtract && operands.empty()) ||
        (op == LanguageKeyword::Divide && operands.size() < 2)) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectsAtLeastOperandsGot>(
            forms_.span(tokens_, form),
            op,
            op == LanguageKeyword::Divide ? 2 : 1,
            operands.size()));
    }

    if (operands.empty()) {
        return ok<Result>(store_integer(SignedMagnitude{op == LanguageKeyword::Multiply ? 1 : 0}));
    }

    auto evaluate_result2{eval(operands.front())};
    RETURN_IF_ERROR(evaluate_result2);
    auto first = *evaluate_result2;
    auto type = first.kind();

    if (is_float(first)) {
        auto fold = [&](auto result) -> ErrorOr<decltype(result)> {
            using Result = ErrorOr<decltype(result)>;

            using Float = decltype(result);
            if (op == LanguageKeyword::Subtract && operands.size() == 1) {
                result = -result;
            }

            for (auto const operand : operands.subspan(1)) {
                auto evaluate_result{eval(operand)};
                RETURN_IF_ERROR(evaluate_result);
                auto const rhs{*evaluate_result};
                if (rhs.kind() != type) {
                    return err<Result>(incompatible(rhs));
                }

                auto const value{static_cast<Float>(float_as_double(rhs))};

                switch (op) {
                    case LanguageKeyword::Add:
                        result += value;
                        break;
                    case LanguageKeyword::Subtract:
                        result -= value;
                        break;
                    case LanguageKeyword::Multiply:
                        result *= value;
                        break;
                    case LanguageKeyword::Divide:
                        if (value == 0) {
                            if constexpr (std::same_as<Float, float>) {
                                return err<Result>(
                                    diagnostics_.add<DiagnosticKind::Float32DivisionByZero>(
                                        forms_.span(tokens_, form), result, value));
                            } else {
                                return err<Result>(
                                    diagnostics_.add<DiagnosticKind::Float64DivisionByZero>(
                                        forms_.span(tokens_, form), result, value));
                            }
                        }

                        result /= value;
                        break;
                    default:
                        std::unreachable();
                }

                if (!std::isfinite(result)) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::FloatingResultOutOfRange>(
                        forms_.span(tokens_, form)));
                }
            }

            return ok<Result>(result);
        };

        if (type == ValueKind::Float32) {
            auto fold_result{fold(float32(first))};
            RETURN_IF_ERROR(fold_result);

            return ok<Result>(store_float32(*fold_result));
        }

        auto fold_result2{fold(float64(first))};
        RETURN_IF_ERROR(fold_result2);

        return ok<Result>(store_float64(*fold_result2));
    }

    if (type != ValueKind::Integer) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedNumberGot>(
            forms_.span(tokens_, origin(first)), spelling(first)));
    }

    auto n{integer(first)};
    if (op == LanguageKeyword::Subtract && operands.size() == 1) {
        n = SignedMagnitude::from_parts(!n.negative, n.magnitude);
    }

    for (auto const operand : operands.subspan(1)) {
        auto evaluate_result3{eval(operand)};
        RETURN_IF_ERROR(evaluate_result3);
        auto const rhs{*evaluate_result3};
        if (rhs.kind() != type) {
            return err<Result>(incompatible(rhs));
        }

        auto v = integer(rhs);
        auto a = n.magnitude;
        auto b = v.magnitude;
        constexpr auto max = std::numeric_limits<std::uint64_t>::max();

        if (op == LanguageKeyword::Multiply || op == LanguageKeyword::Divide) {
            if (op == LanguageKeyword::Divide && b == 0) {
                return err<Result>(diagnostics_.add<DiagnosticKind::IntegerDivisionByZero>(
                    forms_.span(tokens_, form), n));
            }

            if (op == LanguageKeyword::Multiply && b && a > max / b) {
                return err<Result>(diagnostics_.add<DiagnosticKind::IntegerMultiplicationOverflow>(
                    forms_.span(tokens_, form), a, b));
            }

            n = SignedMagnitude::from_parts(n.negative != v.negative,
                                            op == LanguageKeyword::Multiply ? a * b : a / b);
        } else {
            auto sign = v.negative != (op == LanguageKeyword::Subtract);
            if (n.negative == sign) {
                if (a > max - b) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::IntegerAdditionOrSubtractionOverflow>(
                            forms_.span(tokens_, form), op, a, b));
                }

                n = SignedMagnitude::from_parts(sign, a + b);
            } else {
                n = SignedMagnitude::from_parts(a > b ? n.negative : sign, a > b ? a - b : b - a);
            }
        }
    }

    return ok<Result>(store_integer(n));
}

auto Interpreter::boolean(FormId const form, std::string_view const purpose) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto id_result{eval(form)};
    RETURN_IF_ERROR(id_result);
    auto const id{*id_result};
    if (id.kind() != ValueKind::Boolean) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeTrueOrFalse>(
            forms_.span(tokens_, form), purpose));
    }

    return ok<Result>(boolean(id));
}

auto Interpreter::bounded_integer(FormId const form, std::string_view const purpose)
    -> ErrorOr<int> {
    using Result = ErrorOr<int>;

    auto n_result{integer(form, purpose)};
    RETURN_IF_ERROR(n_result);
    auto const n{*n_result};
    auto const max{static_cast<std::uint64_t>(std::numeric_limits<int>::max())};
    if (n.magnitude > max + static_cast<unsigned>(n.negative)) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::IsOutOfRange>(forms_.span(tokens_, form), purpose));
    }

    return ok<Result>(static_cast<int>(n.negative ? -static_cast<std::int64_t>(n.magnitude)
                                                  : static_cast<std::int64_t>(n.magnitude)));
}
}
