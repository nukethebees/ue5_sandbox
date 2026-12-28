#include "interpreter.h"

#include "cpp_requests.h"
#include "property.h"
#include "s7_exports.h"
#include "semantic_columns.h"
#include <ioj/enum_traits.h>
#include <ioj/min_max.h>
#include <ioj/require.h>

#include <lispb/builtin_function.h>
#include <lispb/constant_id.h>
#include <lispb/diagnostics.h>
#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/index.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/module_lookups.h>
#include <lispb/module_symbol_id.h>
#include <lispb/packed_integer_value.h>
#include <lispb/records.h>
#include <lispb/s7_export_flags.h>
#include <lispb/s7_field_flags.h>
#include <lispb/semantic_range.h>
#include <lispb/signed_magnitude.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tagged_unions.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <bit>
#include <cassert>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
using P = LanguageKeyword;

namespace {
class EvaluationDepthGuard {
  public:
    explicit EvaluationDepthGuard(unsigned& depth)
        : depth_{depth} {
        ++depth_;
    }

    ~EvaluationDepthGuard() { --depth_; }

    EvaluationDepthGuard(EvaluationDepthGuard const&) = delete;
    auto operator=(EvaluationDepthGuard const&) -> EvaluationDepthGuard& = delete;

  private:
    unsigned& depth_;
};

class ActiveSymbolGuard {
  public:
    ActiveSymbolGuard(std::vector<ModuleSymbolId>& active, ModuleSymbolId id)
        : active_{active} {
        active_.push_back(id);
    }

    ~ActiveSymbolGuard() { active_.pop_back(); }

    ActiveSymbolGuard(ActiveSymbolGuard const&) = delete;
    auto operator=(ActiveSymbolGuard const&) -> ActiveSymbolGuard& = delete;

  private:
    std::vector<ModuleSymbolId>& active_;
};

auto current_frame(EvalContext const& context) -> Index<LexicalFrame> {
    if (context.frames.empty()) {
        return {};
    }

    return Index<LexicalFrame>{static_cast<std::uint32_t>(context.frames.size() - 1)};
}

class LexicalFrameGuard {
  public:
    LexicalFrameGuard(EvalContext& context, Index<LexicalFrame> parent)
        : context_{context} {
        auto const offset{static_cast<std::uint32_t>(context.binding_names.size())};
        context.frames.push_back({parent, {offset, 0}});
    }

    ~LexicalFrameGuard() {
        auto const offset{context_.frames.back().bindings.offset};
        context_.binding_names.resize(offset);
        context_.binding_values.resize(offset);
        context_.frames.pop_back();
    }

    LexicalFrameGuard(LexicalFrameGuard const&) = delete;
    auto operator=(LexicalFrameGuard const&) -> LexicalFrameGuard& = delete;

  private:
    EvalContext& context_;
};
}

/* **************************************** */
// Entry points
/* **************************************** */
Interpreter::Interpreter(Diagnostics& diagnostics,
                         Strings& strings,
                         Tokens const& tokens,
                         Forms const& forms,
                         ModuleLookups& module_lookups)
    : graph{strings}
    , diagnostics_{diagnostics}
    , strings_{strings}
    , tokens_{tokens}
    , forms_{forms}
    , module_lookups_{module_lookups} {
    for (auto const function : ioj::EnumTraits<BuiltinFunction>::values) {
        builtin_names_[function] = strings_.intern(to_serialized_string(function));
    }

    constexpr auto widths{BitWidth::value_layout.range};
    for (auto width{widths.min}; width <= widths.max; ++width) {
        BitWidth const bits{width};
        builtin_types_.emplace(strings_.intern(std::format("i{}", width)),
                               TypeId::make_signed_integer(bits));
        builtin_types_.emplace(strings_.intern(std::format("u{}", width)),
                               TypeId::make_unsigned_integer(bits));
    }

    builtin_types_.emplace(strings_.intern("f32"),
                           TypeId::make_floating_point(FloatingPointFormat::Ieee754Binary32));
    builtin_types_.emplace(strings_.intern("f64"),
                           TypeId::make_floating_point(FloatingPointFormat::Ieee754Binary64));
    builtin_types_.emplace(strings_.intern("bool"), TypeId::make_boolean());
}

auto Interpreter::run(std::span<FormSpan const> root_form_spans) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const module_count{root_form_spans.size()};

    graph.register_type(TypeKind::Boolean, "bool");
    graph.register_type(TypeKind::Macro, "macro");
    graph.register_type(TypeKind::ExportCpp, "export-cpp");
    graph.register_type(TypeKind::ExportS7, "export-s7");

    // Resolve even unreferenced declarations before evaluating the remaining roots.
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        ModuleId const module{module_index};
        auto const& declarations{module_lookups_.declarations(module)};
        auto const count{declarations.size()};
        for (std::uint32_t row{}; row < count; ++row) {
            if (declarations.keywords()[row] != P::Macro) {
                EvalContext context;
                RETURN_IF_ERROR(resolve_symbol(context, ModuleSymbolId{module, row}));
            }
        }
    }

    for (auto const roots : root_form_spans) {
        for (auto form : forms_.ids(roots)) {
            auto const word{forms_.head_keyword(form)};
            if (word && (*word == P::Definition || is_type_declaration(*word))) {
                continue;
            }

            EvalContext context;
            RETURN_IF_ERROR(eval(context, form));
        }
    }

    return {};
}

auto Interpreter::eval(EvalContext& context, FormId form) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;

    if (context.depth == EvalContext::max_depth) {
        return err<Result>(diagnostics_.add<DiagnosticKind::EvaluationDepthLimitExceeded>(
            forms_.span(form), EvalContext::max_depth));
    }

    EvaluationDepthGuard const depth_guard{context.depth};
    auto& exprs{context.exprs};
    switch (form.kind()) {
        case FormKind::String:
            return ok<Result>(exprs.add_string(form, tokens_.text_id(forms_.token(form))));
        case FormKind::Boolean:
            return ok<Result>(exprs.add_boolean(
                form, static_cast<std::uint8_t>(tokens_.payload(forms_.token(form)))));
        case FormKind::Integer: {
            auto const token{forms_.token(form)};
            return ok<Result>(exprs.add_integer(
                form, tokens_.literal_integer_type(token), tokens_.literal_integer(token)));
        }
        case FormKind::Float32:
            return ok<Result>(exprs.add_float32(form, tokens_.literal_float32(forms_.token(form))));
        case FormKind::Float64:
            return ok<Result>(exprs.add_float64(form, tokens_.literal_float64(forms_.token(form))));
        case FormKind::Symbol:
            return lookup_value(context, form);
        case FormKind::RawLiteral:
            return ok<Result>(exprs.add_syntax(form, form));
        case FormKind::List:
            break;
    }

    auto const children{forms_.children(form)};
    if (children.empty()) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(forms_.span(form)));
    }

    if (auto const keyword{forms_.head_keyword(form)}) {
        switch (*keyword) {
            case LanguageKeyword::Let:
                return eval_let(context, form);
            case LanguageKeyword::Splice:
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::SpliceRequiresASiblingExpansionContext>(
                        forms_.span(form)));
            case LanguageKeyword::Quote:
                if (children.size() != 2) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                            forms_.span(form)));
                }

                return ok<Result>(exprs.add_syntax(form, children[1]));
            case LanguageKeyword::Unquote:
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::UnquoteOutsideQuasiquote>(forms_.span(form)));
            case LanguageKeyword::UnquoteSplicing:
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresAQuasiquotedList>(
                        forms_.span(form)));
            default:
                break;
        }
    }

    auto const head{eval(context, children.front())};
    RETURN_IF_ERROR(head);

    std::vector<ExprId> arguments;
    arguments.reserve(children.size() - 1);
    for (auto const child : children.subspan(1)) {
        auto const argument{eval(context, child)};
        RETURN_IF_ERROR(argument);
        arguments.push_back(*argument);
    }

    return apply(context, form, *head, arguments);
}

/* **************************************** */
// Expression evaluation
/* **************************************** */
auto Interpreter::apply(EvalContext& context,
                        FormId form,
                        ExprId head,
                        std::span<ExprId const> arguments) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;

    if (head.kind() != ExprKind::BuiltinFunction) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedCallableGot>(
            forms_.span(forms_.children(form).front()), spelling(context, head)));
    }

    auto const op{context.exprs.builtin_function(head)};
    switch (op) {
        case BuiltinFunction::Add:
        case BuiltinFunction::Subtract:
        case BuiltinFunction::Multiply:
        case BuiltinFunction::Divide:
            return apply_arithmetic(context, form, op, arguments);
        case BuiltinFunction::MapHeader:
        case BuiltinFunction::Alignment:
        case BuiltinFunction::Minimum:
        case BuiltinFunction::Maximum:
        case BuiltinFunction::Positive:
        case BuiltinFunction::Nonnegative:
        case BuiltinFunction::Finite:
        case BuiltinFunction::AllowNone:
        case BuiltinFunction::Form:
            return apply_export_option(context, form, op, arguments);
        case BuiltinFunction::Prelude:
        case BuiltinFunction::Epilogue:
        case BuiltinFunction::ReaderIncludes:
            return apply_export_lines(context, form, op, arguments);
        case BuiltinFunction::Namespace:
            return apply_namespace(context, form, arguments);
        case BuiltinFunction::Header:
            return apply_header(context, form, arguments);
        case BuiltinFunction::Map:
            return apply_map(context, form, arguments);
        case BuiltinFunction::Post:
            return apply_post(context, form, arguments);
        case BuiltinFunction::ExportCpp:
            return apply_export_cpp(context, form, arguments);
        case BuiltinFunction::Field:
            return apply_s7_field(context, form, arguments);
        case BuiltinFunction::S7Type:
            return apply_s7_type(context, form, arguments);
        case BuiltinFunction::Constructors:
        case BuiltinFunction::Readers:
            return apply_s7_group(context, form, op, arguments);
        default:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(forms_.span(form)));
    }
}

auto Interpreter::apply_arithmetic(EvalContext& context,
                                   FormId form,
                                   BuiltinFunction op,
                                   std::span<ExprId const> operands) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;

    auto const name{builtin_names_[op]};
    auto const operand_count{operands.size()};
    if (operand_count < 2) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectsAtLeastOperandsGot>(
            forms_.span(form), name, 2u, operand_count));
    }

    auto& exprs{context.exprs};
    auto const first{operands.front()};
    auto const type{exprs.type(first)};
    auto const kind{type.kind()};
    if (!is_fundamental_integer(kind) && kind != TypeKind::FloatingPoint) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedNumberGot>(
            forms_.span(exprs.origin(first)), spelling(context, first)));
    }

    auto const rest{operands.subspan(1)};
    bool has_unknown{first.kind() == ExprKind::Unknown};
    for (auto const operand : rest) {
        if (exprs.type(operand) != type) {
            return err<Result>(diagnostics_.add<DiagnosticKind::IncompatibleOperand>(
                forms_.span(exprs.origin(operand)), name, spelling(context, operand)));
        }

        has_unknown = has_unknown || operand.kind() == ExprKind::Unknown;
    }

    if (has_unknown) {
        return ok<Result>(exprs.add_unknown(form, type));
    }

    if (kind == TypeKind::FloatingPoint) {
        auto fold = [&](auto read, auto store) -> Result {
            auto result{(exprs.*read)(first)};
            constexpr auto division_by_zero{std::same_as<decltype(result), float>
                                                ? DiagnosticKind::Float32DivisionByZero
                                                : DiagnosticKind::Float64DivisionByZero};

            for (auto const rhs : rest) {
                auto const value{(exprs.*read)(rhs)};
                switch (op) {
                    case BuiltinFunction::Add:
                        result += value;
                        break;
                    case BuiltinFunction::Subtract:
                        result -= value;
                        break;
                    case BuiltinFunction::Multiply:
                        result *= value;
                        break;
                    case BuiltinFunction::Divide:
                        if (value == 0) {
                            return err<Result>(diagnostics_.add<division_by_zero>(
                                forms_.span(form), result, value));
                        }

                        result /= value;
                        break;
                    default:
                        std::unreachable();
                }

                ioj::require(std::isfinite(result), "floating arithmetic overflow");
            }

            return ok<Result>((exprs.*store)(form, result));
        };

        if (type.floating_point() == FloatingPointFormat::Ieee754Binary32) {
            return fold(&Exprs::float32, &Exprs::add_float32);
        }

        return fold(&Exprs::float64, &Exprs::add_float64);
    }

    auto const range{integer_range(graph.bit_width(type), graph.is_signed_integer(type))};
    constexpr auto max{std::numeric_limits<std::uint64_t>::max()};
    auto result{exprs.integer(first)};
    for (auto const rhs : rest) {
        auto const value{exprs.integer(rhs)};
        auto const a{result.magnitude};
        auto const b{value.magnitude};
        switch (op) {
            case BuiltinFunction::Add:
            case BuiltinFunction::Subtract: {
                auto const negative{value.negative != (op == BuiltinFunction::Subtract)};
                if (result.negative == negative) {
                    ioj::require(a <= max - b, "integer arithmetic overflow");
                    result = SignedMagnitude::from_parts(negative, a + b);
                } else if (a >= b) {
                    result = SignedMagnitude::from_parts(result.negative, a - b);
                } else {
                    result = SignedMagnitude::from_parts(negative, b - a);
                }

                break;
            }
            case BuiltinFunction::Multiply:
                ioj::require(b == 0 || a <= max / b, "integer arithmetic overflow");
                result = SignedMagnitude::from_parts(result.negative != value.negative, a * b);
                break;
            case BuiltinFunction::Divide:
                if (b == 0) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::IntegerDivisionByZero>(
                        forms_.span(form), result));
                }

                result = SignedMagnitude::from_parts(result.negative != value.negative, a / b);
                break;
            default:
                std::unreachable();
        }

        ioj::require(result >= range.min && result <= range.max, "integer arithmetic overflow");
    }

    return ok<Result>(exprs.add_integer(form, type, result));
}

auto Interpreter::lookup_lexical(EvalContext const& context, StringId name)
    -> std::optional<ExprId> {
    auto id{current_frame(context)};
    while (id != Index<LexicalFrame>{}) {
        auto const& frame{context.frames[id.value]};
        for (auto i{frame.bindings.end()}; i > frame.bindings.offset; --i) {
            if (context.binding_names[i - 1] == name) {
                return context.binding_values[i - 1];
            }
        }

        id = frame.parent;
    }

    return {};
}

auto Interpreter::lookup_value(EvalContext& context, FormId form) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;

    auto const token{forms_.token(form)};
    auto const name{tokens_.text_id(token)};
    if (auto const value{lookup_lexical(context, name)}) {
        return ok<Result>(*value);
    }

    ModuleId const module{tokens_.span(token).file};
    if (auto const id{module_lookups_.try_lookup(tokens_, module, name)}) {
        if (module_lookups_.keyword(*id) != LanguageKeyword::Macro) {
            return eval_symbol(context, *id);
        }
    } else {
        if (auto const type{builtin_types_.find(name)}; type != builtin_types_.end()) {
            return ok<Result>(context.exprs.add_type(form, type->second));
        }

        for (auto const function : ioj::EnumTraits<BuiltinFunction>::values) {
            if (builtin_names_[function] == name) {
                return ok<Result>(context.exprs.add_builtin_function(form, function));
            }
        }
    }

    return err<Result>(diagnostics_.add<DiagnosticKind::UnboundSymbol>(
        forms_.span(form), tokens_.text(strings_, token)));
}

auto Interpreter::eval_let(EvalContext& context, FormId form) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;

    auto const args{forms_.children(form).subspan(1)};
    if (args.size() != 2) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::PositionalCount>(forms_.token_span(form), P::Let, 2u));
    }

    auto const binding_list{args.front()};
    if (binding_list.kind() != FormKind::List) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAList>(
            forms_.token_span(binding_list), "let bindings"));
    }

    LexicalFrameGuard const guard{context, current_frame(context)};
    auto const offset{context.frames.back().bindings.offset};
    auto const bindings{forms_.children(binding_list)};
    for (auto binding : bindings) {
        if (binding.kind() != FormKind::List) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
                forms_.token_span(binding)));
        }

        auto const pair{forms_.children(binding)};
        if (pair.size() != 2) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
                forms_.token_span(binding)));
        }

        auto const name_form{pair.front()};
        if (name_form.kind() != FormKind::Symbol) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
                forms_.token_span(name_form)));
        }

        auto const name{tokens_.text_id(forms_.token(name_form))};
        if (std::ranges::contains(std::span{context.binding_names}.subspan(offset), name)) {
            return err<Result>(diagnostics_.add<DiagnosticKind::DuplicateBinding>(
                forms_.token_span(name_form), name));
        }

        auto const value{eval(context, pair[1])};
        RETURN_IF_ERROR(value);
        context.binding_names.push_back(name);
        context.binding_values.push_back(*value);
    }

    // All initializers see only the enclosing environment.
    context.frames.back().bindings.count = static_cast<std::uint32_t>(bindings.size());
    return eval(context, args[1]);
}

auto Interpreter::resolve_symbol(EvalContext& context, ModuleSymbolId id) -> ErrorOr<ConstantId> {
    using Result = ErrorOr<ConstantId>;

    if (auto const constant{module_lookups_.try_resolved(id)}) {
        return ok<Result>(*constant);
    }

    auto const matches = [id](ModuleSymbolId active) {
        return active.owner == id.owner && active.index == id.index;
    };
    if (auto const first{std::ranges::find_if(context.active, matches)};
        first != context.active.end()) {
        std::string path;
        for (auto dependency : std::ranges::subrange{first, context.active.end()}) {
            path += strings_.view(module_lookups_.name(dependency));
            path += " -> ";
        }
        path += strings_.view(module_lookups_.name(id));

        return err<Result>(diagnostics_.add<DiagnosticKind::CyclicDeclaration>(
            forms_.span(module_lookups_.form(id)), path));
    }

    auto const constant{build_symbol(context, id)};
    RETURN_IF_ERROR(constant);

    module_lookups_.resolve(id, *constant);
    return constant;
}

auto Interpreter::build_symbol(EvalContext& context, ModuleSymbolId id) -> ErrorOr<ConstantId> {
    using Result = ErrorOr<ConstantId>;

    auto const form{module_lookups_.form(id)};
    if (context.depth == EvalContext::max_depth) {
        return err<Result>(diagnostics_.add<DiagnosticKind::EvaluationDepthLimitExceeded>(
            forms_.span(form), EvalContext::max_depth));
    }

    EvaluationDepthGuard const depth_guard{context.depth};
    ActiveSymbolGuard const active_guard{context.active, id};
    LexicalFrameGuard const frame_guard{context, {}};

    ExprId value;
    if (module_lookups_.keyword(id) == P::Definition) {
        ASSIGN_OR_RETURN(value, eval(context, forms_.children(form)[2]));
    } else {
        auto const type{analyze_type(context, id)};
        RETURN_IF_ERROR(type);

        value = context.exprs.add_type(form, *type);
    }

    return ok<Result>(constants_.add(context.exprs, value));
}

auto Interpreter::eval_symbol(EvalContext& context, ModuleSymbolId id) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;

    auto const constant{resolve_symbol(context, id)};
    RETURN_IF_ERROR(constant);

    return ok<Result>(constants_.materialize(*constant, context.exprs));
}

auto Interpreter::integer(EvalContext& context, FormId form, std::string_view purpose)
    -> ErrorOr<SignedMagnitude> {
    using Result = ErrorOr<SignedMagnitude>;

    ExprId id;
    ASSIGN_OR_RETURN(id, eval(context, form));
    return integer_value(context, id, form, purpose);
}

auto Interpreter::integer_value(EvalContext const& context,
                                ExprId id,
                                FormId form,
                                std::string_view purpose) -> ErrorOr<SignedMagnitude> {
    using Result = ErrorOr<SignedMagnitude>;

    if (id.kind() == ExprKind::Float32Literal) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedIntegerGotFloat32>(
            forms_.span(form), purpose, context.exprs.float32(id)));
    }

    if (id.kind() == ExprKind::Float64Literal) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedIntegerGotFloat64>(
            forms_.span(form), purpose, context.exprs.float64(id)));
    }

    if (id.kind() != ExprKind::IntegerLiteral) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAnIntegerGot>(
            forms_.span(form), purpose, spelling(context, id)));
    }

    return ok<Result>(context.exprs.integer(id));
}

auto Interpreter::spelling(EvalContext const& context, ExprId id) const -> std::string {
    switch (id.kind()) {
        case ExprKind::Macro:
            std::unreachable();
        case ExprKind::ExportCpp:
            return std::string{to_serialized_string(BuiltinFunction::ExportCpp)};
        case ExprKind::ExportS7:
            return std::string{to_serialized_string(BuiltinFunction::ExportS7)};
        case ExprKind::ExportConfig:
            return std::string{to_serialized_string(context.exprs.export_config(id).operation)};
        case ExprKind::BooleanLiteral:
            return context.exprs.boolean(id) ? "true" : "false";
        case ExprKind::StringLiteral:
            return "string";
        case ExprKind::Syntax:
            return "quoted syntax";
        case ExprKind::Type:
            return "type";
        case ExprKind::BuiltinFunction:
            return std::string{to_serialized_string(context.exprs.builtin_function(id))};
        case ExprKind::IntegerLiteral: {
            auto const type{context.exprs.type(id)};
            return std::format("{}{}{}",
                               to_string(context.exprs.integer(id)),
                               graph.is_signed_integer(type) ? 'i' : 'u',
                               graph.bit_width(type));
        }
        case ExprKind::Float32Literal:
            return format_float_literal(context.exprs.float32(id));
        case ExprKind::Float64Literal:
            return format_float_literal(context.exprs.float64(id));
        case ExprKind::Unknown:
            return "unknown";
    }

    std::unreachable();
}

auto Interpreter::boolean(EvalContext& context, FormId const form, std::string_view const purpose)
    -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    ExprId id;
    ASSIGN_OR_RETURN(id, eval(context, form));
    return boolean_value(context, id, form, purpose);
}

auto Interpreter::boolean_value(EvalContext const& context,
                                ExprId id,
                                FormId form,
                                std::string_view purpose) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    if (id.kind() != ExprKind::BooleanLiteral) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::MustBeTrueOrFalse>(forms_.span(form), purpose));
    }

    return ok<Result>(context.exprs.boolean(id));
}

auto Interpreter::bounded_integer(EvalContext& context,
                                  FormId const form,
                                  std::string_view const purpose) -> ErrorOr<int> {
    using Result = ErrorOr<int>;

    ExprId id;
    ASSIGN_OR_RETURN(id, eval(context, form));
    return bounded_integer_value(context, id, form, purpose);
}

auto Interpreter::bounded_integer_value(EvalContext const& context,
                                        ExprId id,
                                        FormId form,
                                        std::string_view purpose) -> ErrorOr<int> {
    using Result = ErrorOr<int>;

    auto const n_result{integer_value(context, id, form, purpose)};
    RETURN_IF_ERROR(n_result);
    auto const n{*n_result};
    auto const max{static_cast<std::uint64_t>(std::numeric_limits<int>::max())};
    if (n.magnitude > max + static_cast<unsigned>(n.negative)) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::IsOutOfRange>(forms_.span(form), purpose));
    }

    return ok<Result>(static_cast<int>(n.negative ? -static_cast<std::int64_t>(n.magnitude)
                                                  : static_cast<std::int64_t>(n.magnitude)));
}

/* **************************************** */
// Operands and properties
/* **************************************** */
auto Interpreter::operands(FormId form, P kind, std::size_t required)
    -> ErrorOr<std::span<FormId const>> {
    using Result = ErrorOr<std::span<FormId const>>;
    auto const args{forms_.children(form).subspan(1)};
    if (args.size() < required) {
        return err<Result>(diagnostics_.add<DiagnosticKind::PositionalCount>(
            forms_.token_span(form), kind, required));
    }

    return ok<Result>(args);
}

auto Interpreter::keyword(FormId form, std::string_view purpose, bool (*allowed)(P) noexcept)
    -> ErrorOr<P> {
    using Result = ErrorOr<P>;

    auto spelling{forms_.text_id(diagnostics_, form, purpose)};
    RETURN_IF_ERROR(spelling);
    if (auto const value{tokens_.keyword(forms_.token(form))}; value && allowed(*value)) {
        return ok<Result>(*value);
    }

    return err<Result>(diagnostics_.add<DiagnosticKind::UnknownKeyword>(
        forms_.token_span(form), purpose, *spelling));
}

auto Interpreter::enum_helpers(FormId list) -> ErrorOr<std::vector<P>> {
    using Result = ErrorOr<std::vector<P>>;

    auto const purpose{to_serialized_string(P::Helpers)};
    if (list.kind() != FormKind::List) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::MustBeAList>(forms_.token_span(list), purpose));
    }

    KeywordMask seen;
    std::vector<P> values;
    for (auto item : forms_.children(list)) {
        auto value{keyword(item, purpose, is_schema_enum_helper)};
        RETURN_IF_ERROR(value);
        auto const index{std::to_underlying(*value)};
        if (seen.test(index)) {
            return err<Result>(diagnostics_.add<DiagnosticKind::HasAnInvalidOrDuplicateHelper>(
                forms_.token_span(item), purpose));
        }

        seen.set(index);
        values.push_back(*value);
    }

    return ok<Result>(std::move(values));
}

auto Interpreter::width(EvalContext& context, FormId form, std::string_view purpose)
    -> ErrorOr<BitWidth> {
    using Result = ErrorOr<BitWidth>;

    auto value{bounded_integer(context, form, purpose)};
    RETURN_IF_ERROR(value);
    if (*value < 1 || *value > 64) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeInTheRangeGot>(
            forms_.span(form), purpose, 1, 64, *value));
    }

    return ok<Result>(BitWidth{static_cast<std::uint8_t>(*value)});
}

auto Interpreter::string_list(FormId form, LanguageKeyword key) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const purpose{to_serialized_string(key)};
    if (form.kind() != FormKind::List) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::MustBeAList>(forms_.token_span(form), purpose));
    }

    auto const children{forms_.children(form)};
    std::vector<StringId> result;
    result.reserve(children.size());

    auto const identifiers{key == P::Groups || key == P::ContiguousGroups};
    for (auto const child : children) {
        ASSIGN_OR_RETURN(result.emplace_back(),
                         identifiers ? forms_.identifier(diagnostics_, child, purpose)
                                     : forms_.text_id(diagnostics_, child, purpose));
    }

    return ok<Result>(std::move(result));
}

auto Interpreter::evaluate_type(EvalContext& context, FormId form) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    ExprId id;
    ASSIGN_OR_RETURN(id, eval(context, form));
    return type_value(context, id, form);
}

auto Interpreter::type_value(EvalContext const& context, ExprId id, FormId form)
    -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    if (id.kind() == ExprKind::Type) {
        return ok<Result>(context.exprs.type_value(id));
    }

    switch (form.kind()) {
        case FormKind::Integer:
        case FormKind::Float32:
        case FormKind::Float64:
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedTypeGot>(
                forms_.span(form), tokens_.text_id(forms_.token(form))));
        default:
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedTypeGot>(
                forms_.span(form), spelling(context, id)));
    }
}

/* **************************************** */
// Type analysis
/* **************************************** */
auto Interpreter::analyze_type(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId> {
    switch (module_lookups_.keyword(symbol)) {
        case P::Enum:
        case P::TaggedUnion:
            return analyze_enum(context, symbol);
        case P::EnumArray:
            return analyze_enum_array(context, symbol);
        case P::FloatingPoint:
            return analyze_floating_point(symbol);
        case P::IntegerScalar:
            return analyze_integer_scalar(context, symbol);
        case P::Record:
        case P::PackedRecord:
            return analyze_record(context, symbol);
        case P::Table:
            return analyze_soa(context, symbol);
        default:
            std::unreachable();
    }
}

auto Interpreter::analyze_initializer(EvalContext& context, FormId form, TypeId type)
    -> ErrorOr<Initializer> {
    using Result = ErrorOr<Initializer>;

    auto const add = [](InitializerKind kind, auto& column, auto value) {
        auto const index{static_cast<std::uint32_t>(column.size())};
        column.push_back(value);

        return Initializer{kind, index};
    };

    if (form.kind() == FormKind::RawLiteral) {
        auto const token{forms_.token(form)};
        if (tokens_.keyword(token) != P::Cpp) {
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedAInitializer>(
                forms_.token_span(form), P::Cpp));
        }

        return ok<Result>(add(InitializerKind::target,
                              graph.records_.initializer_values.texts,
                              tokens_.text_id(token)));
    }

    ExprId id;
    ASSIGN_OR_RETURN(id, eval(context, form));

    bool use_default{};
    if (id.kind() == ExprKind::Syntax) {
        auto const quoted{context.exprs.quoted(id)};
        use_default = quoted.kind() == FormKind::Symbol &&
                      tokens_.keyword(forms_.token(quoted)) == P::Default;
    }

    if (!use_default && id.kind() != ExprKind::IntegerLiteral && !context.exprs.is_float(id) &&
        id.kind() != ExprKind::BooleanLiteral) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::ExpectedAScalarInitializerOrCppExpression>(
                forms_.token_span(form)));
    }

    auto& records{graph.records_};
    auto& values{records.initializer_values};
    auto const source{context.exprs.type(id)};
    switch (type.kind()) {
        case TypeKind::Boolean:
            if (!use_default && source != TypeId::make_boolean()) {
                break;
            }

            return ok<Result>(
                Initializer{InitializerKind::boolean,
                            static_cast<std::uint32_t>(!use_default && context.exprs.boolean(id))});
        case TypeKind::SignedInteger:
        case TypeKind::UnsignedInteger:
        case TypeKind::IntegerScalar: {
            if (!use_default && source != graph.integer_base_type(type)) {
                break;
            }

            auto number{use_default ? SignedMagnitude{} : context.exprs.integer(id)};
            if (type.kind() == TypeKind::IntegerScalar) {
                auto const row{type.integer_scalar().value()};
                auto const& domain{graph.integer_scalars_};
                auto const minimum{domain.minimum_value[row]};
                auto const maximum{domain.maximum_value[row]};
                if (use_default) {
                    number = std::clamp(number, minimum, maximum);
                } else if ((number < minimum || number > maximum) &&
                           !std::ranges::contains(
                               domain.named_codes[row], number, &NamedCode::value)) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::IntegerInitializerIsOutOfRange>(
                            forms_.span(form), graph.name(type)));
                }
            }

            return ok<Result>(add(InitializerKind::integer, values.integers, number));
        }
        case TypeKind::FloatingPoint:
        case TypeKind::FloatingPointScalar: {
            auto base{type};
            if (type.kind() == TypeKind::FloatingPointScalar) {
                base = graph.floating_point_base_types_[type.floating_point_scalar().value()];
            }

            if (!use_default && source != base) {
                break;
            }

            if (base.floating_point() == FloatingPointFormat::Ieee754Binary32) {
                return ok<Result>(add(InitializerKind::float32,
                                      values.float32_values,
                                      use_default ? 0.0f : context.exprs.float32(id)));
            }

            return ok<Result>(add(InitializerKind::float64,
                                  values.float64_values,
                                  use_default ? 0.0 : context.exprs.float64(id)));
        }
        case TypeKind::Record: {
            auto const row{type.record().value()};
            if (use_default && !records.packed[row] && records.constructor_members[row].empty()) {
                return ok<Result>(Initializer{InitializerKind::type_default});
            }
            break;
        }
        default:
            break;
    }

    if (use_default) {
        return err<Result>(diagnostics_.add<DiagnosticKind::UnsupportedTypeDefault>(
            forms_.span(form), graph.name(type)));
    }

    return err<Result>(diagnostics_.add<DiagnosticKind::IncompatibleScalarInitializer>(
        forms_.span(form), graph.name(type)));
}

auto Interpreter::analyze_soa(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    struct Column {
        StringId name;
        TypeId type;
    };

    auto const form{module_lookups_.form(symbol)};
    std::vector<Column> columns;
    for (auto child : forms_.children(form).subspan(2)) {
        if (forms_.head_keyword(child) != P::Column) {
            return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }

        auto args{operands(child, P::Column, 2)};
        RETURN_IF_ERROR(args);
        if (args->size() > 2) {
            return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, (*args)[2]));
        }

        auto name{forms_.identifier(diagnostics_, (*args)[0], "column name")};
        RETURN_IF_ERROR(name);
        auto type{evaluate_type(context, (*args)[1])};
        RETURN_IF_ERROR(type);
        columns.push_back({*name, *type});
    }

    auto const id{graph.register_type(TypeKind::Table, module_lookups_.name(symbol))};
    auto& soas{graph.soas_};
    auto const start{soas.column_name.size()};
    for (auto const& column : columns) {
        soas.append_column(column.name, column.type);
    }

    soas.member_ranges[id.table().value()] = declaration_range(start, soas.column_name.size());
    RETURN_IF_ERROR(resolve_table(id));
    return ok<Result>(id);
}

struct Enumerator {
    StringId name;
    SignedMagnitude code;
    StringId display_name;
    StringId serialized_name;
    std::vector<StringId> groups;
};

struct Enumerators {
    std::vector<Enumerator> values;
    std::vector<std::optional<TypeId>> payloads;
};

auto Interpreter::analyze_enumerator(EvalContext& context,
                                     ModuleSymbolId symbol,
                                     FormId form,
                                     Enumerators& enumerators) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const is_case{module_lookups_.keyword(symbol) == P::TaggedUnion};
    auto args{operands(form, is_case ? P::Case : P::Value, 1)};
    RETURN_IF_ERROR(args);

    Enumerator enumerator{};
    ASSIGN_OR_RETURN(enumerator.name,
                     forms_.identifier(diagnostics_, args->front(), "enumerator name"));

    auto properties{args->subspan(1)};
    std::optional<TypeId> payload;
    if (is_case && !properties.empty()) {
        auto const first{properties.front()};
        if (is_leaf(first.kind()) || !property_key(tokens_, forms_, forms_.children(first))) {
            ASSIGN_OR_RETURN(payload, evaluate_type(context, first));
            properties = properties.subspan(1);
        }
    }

    KeywordMask seen;
    for (auto child : properties) {
        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Value:
                ASSIGN_OR_RETURN(enumerator.code, integer(context, value, "enum value"));
                break;
            case P::DisplayName:
            case P::SerializedName: {
                auto name{forms_.text_id(diagnostics_, value, to_serialized_string(*key))};
                RETURN_IF_ERROR(name);
                auto const display{*key == P::DisplayName};
                if (!name->value) {
                    return diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
                        forms_.token_span(value),
                        std::format("Enum '{}' value '{}' {} name",
                                    strings_.view(module_lookups_.name(symbol)),
                                    strings_.view(enumerator.name),
                                    display ? "display" : "serialized"));
                }

                auto& label{display ? enumerator.display_name : enumerator.serialized_name};
                label = *name;
                break;
            }
            case P::Groups:
                ASSIGN_OR_RETURN(enumerator.groups, string_list(value, *key));
                break;
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    if (!seen.test(std::to_underlying(P::Value)) && !enumerators.values.empty()) {
        auto const previous{enumerators.values.back().code};
        if (previous.negative) {
            enumerator.code = SignedMagnitude::from_parts(true, previous.magnitude - 1);
        } else if (previous.magnitude == (std::numeric_limits<std::uint64_t>::max)()) {
            auto const kind{is_case ? "Tagged union" : "Enum"};
            return diagnostics_.add<DiagnosticKind::ImplicitEnumeratorOverflow>(
                forms_.token_span(args->front()),
                std::format("{} '{}'", kind, strings_.view(module_lookups_.name(symbol))),
                enumerator.name);
        } else {
            enumerator.code = SignedMagnitude{previous.magnitude + 1};
        }
    }

    enumerators.values.push_back(std::move(enumerator));
    if (is_case) {
        enumerators.payloads.push_back(payload);
    }

    return {};
}

auto Interpreter::analyze_enum_array(EvalContext& context, ModuleSymbolId symbol)
    -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    auto const form{module_lookups_.form(symbol)};
    std::optional<TypeId> index_type;
    std::optional<TypeId> value_type;
    for (auto child : forms_.children(form).subspan(2)) {
        auto const key{property_keyword(tokens_, forms_, child)};
        if (key != P::Index && key != P::Value) {
            return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }

        auto& type{key == P::Index ? index_type : value_type};
        if (type) {
            return err<Result>(duplicate_property(diagnostics_, tokens_, forms_, child));
        }

        ASSIGN_OR_RETURN(type, evaluate_type(context, forms_.children(child)[1]));
    }

    if (!index_type || !value_type) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MissingRequiredProperty>(
            forms_.token_span(form), index_type ? P::Value : P::Index));
    }

    auto const array{graph.register_type(TypeKind::EnumArray, module_lookups_.name(symbol))};
    graph.enum_arrays_.index_type.push_back(*index_type);
    graph.enum_arrays_.value_type.push_back(*value_type);
    RETURN_IF_ERROR(validate_enum_array(array));
    return ok<Result>(array);
}

auto Interpreter::collect_cases(EvalContext& context,
                                ModuleSymbolId symbol,
                                Enumerators& enumerators) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    auto const form{module_lookups_.form(symbol)};
    FormId tag_form{};
    for (auto child : forms_.children(form).subspan(2)) {
        auto const head{forms_.head_keyword(child)};
        if (head == P::Tag) {
            if (tag_form.is_valid()) {
                return err<Result>(diagnostics_.add<DiagnosticKind::TaggedUnionHasMoreThanOneTag>(
                    forms_.token_span(child)));
            }

            tag_form = child;
        } else if (head == P::Case) {
            RETURN_IF_ERROR(analyze_enumerator(context, symbol, child, enumerators));
        } else {
            return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }
    }

    if (!tag_form.is_valid()) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::ExpectedForm>(forms_.token_span(form), P::Tag));
    }

    if (enumerators.values.empty()) {
        return err<Result>(diagnostics_.add<DiagnosticKind::TaggedUnionRequiresAtLeastOneCase>(
            forms_.token_span(form)));
    }

    return ok<Result>(tag_form);
}

auto Interpreter::analyze_enum(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    Enumerators enumerators;
    auto form{module_lookups_.form(symbol)};
    auto const tag{module_lookups_.keyword(symbol) == P::TaggedUnion};
    StringId tag_name{};
    if (tag) {
        ASSIGN_OR_RETURN(form, collect_cases(context, symbol, enumerators));
        auto const args{operands(form, P::Tag, 1)};
        RETURN_IF_ERROR(args);
        ASSIGN_OR_RETURN(tag_name, forms_.identifier(diagnostics_, args->front(), "enum name"));
    }

    std::optional<StringId> description;
    std::vector<StringId> contiguous_groups;
    std::vector<P> helpers;
    bool enum_array{};
    std::optional<std::uint8_t> requested_width;
    KeywordMask seen;
    auto const parts{forms_.children(form)};
    for (auto child : parts.subspan(2)) {
        if (!tag && forms_.head_keyword(child) == P::Value) {
            RETURN_IF_ERROR(analyze_enumerator(context, symbol, child, enumerators));
            continue;
        }

        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Description: {
                ASSIGN_OR_RETURN(description, forms_.text_id(diagnostics_, value, "description"));
                auto const text{strings_.view(*description)};
                if (text.find_first_of("\r\n") != std::string_view::npos || text.ends_with('\\')) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::EnumDescriptionMustFitOnOneCommentLine>(
                            forms_.token_span(parts[1])));
                }
                break;
            }
            case P::ContiguousGroups:
                ASSIGN_OR_RETURN(contiguous_groups, string_list(value, *key));
                break;
            case P::BitWidth: {
                auto bits{width(context, value, "enum bit width")};
                RETURN_IF_ERROR(bits);
                requested_width = bits->value();
                break;
            }
            case P::EnumArray:
                ASSIGN_OR_RETURN(enum_array, boolean(context, value, "enum-array"));
                break;
            case P::Helpers:
                ASSIGN_OR_RETURN(helpers, enum_helpers(value));
                break;
            default:
                return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }
    }

    auto& enums{graph.enums_};
    auto& unions{graph.tagged_unions_};
    auto const name{module_lookups_.name(symbol)};
    auto const id{graph.register_type(TypeKind::Enumeration, tag ? tag_name : name)};
    auto const owner{tag ? graph.register_type(TypeKind::TaggedUnion, name) : id};
    auto const row{id.enumeration().value()};
    enums.description[row] = description;
    enums.contiguous_groups.set(row, contiguous_groups);
    enums.helpers.set(row, helpers);
    enums.enum_array[row] = enum_array;

    auto const start{enums.enumerator_name.size()};
    for (auto const& value : enumerators.values) {
        auto const index{enums.append_enumerator()};
        enums.enumerator_name[index] = value.name;
        enums.enumerator_code[index] = value.code;
        enums.enumerator_display_name[index] = value.display_name;
        enums.enumerator_serialized_name[index] = value.serialized_name;
        enums.enumerator_groups.set(index, value.groups);
    }

    enums.value_ranges[row] = declaration_range(start, enums.enumerator_name.size());
    RETURN_IF_ERROR(resolve_enum(id, owner, requested_width));

    if (tag) {
        assert(enumerators.payloads.size() == enumerators.values.size());
        unions.tags.push_back(id);
        auto const case_start{unions.case_types.size()};
        unions.case_types.append_range(enumerators.payloads);
        unions.case_ranges[owner.tagged_union().value()] =
            declaration_range(case_start, unions.case_types.size());
        RETURN_IF_ERROR(resolve_width(owner));
    }

    return ok<Result>(owner);
}

struct RecordMember {
    StringId name;
    TypeId type;
    StringId accessor_key{};
    Initializer initializer{};
};

auto Interpreter::analyze_record_member(EvalContext& context,
                                        FormId form,
                                        bool packed,
                                        std::optional<TypeId>& accessor_enum,
                                        std::vector<RecordMember>& members) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Member, 2)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, (*args)[0], "record member name")};
    RETURN_IF_ERROR(name);
    auto type{evaluate_type(context, (*args)[1])};
    RETURN_IF_ERROR(type);

    RecordMember member{*name, *type};
    for (auto child : args->subspan(2)) {
        auto const key{property_keyword(tokens_, forms_, child)};
        if (!packed && key == P::Default) {
            if (member.initializer.kind != InitializerKind::absent) {
                return duplicate_property(diagnostics_, tokens_, forms_, child);
            }

            ASSIGN_OR_RETURN(member.initializer,
                             analyze_initializer(context, forms_.children(child)[1], member.type));
            continue;
        }

        if (key != P::EnumAccessor) {
            return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
        if (member.accessor_key.value) {
            return duplicate_property(diagnostics_, tokens_, forms_, child);
        }

        auto const value{forms_.children(child)[1]};
        auto const parts{value.kind() == FormKind::List ? forms_.children(value)
                                                        : std::span<FormId const>{}};
        if (parts.size() != 2) {
            return diagnostics_.add<DiagnosticKind::ExpectedEnumAccessorEnumEnumerator>(
                forms_.token_span(value));
        }

        auto accessor{evaluate_type(context, parts[0])};
        RETURN_IF_ERROR(accessor);

        if (!packed || member.type != TypeId::make_boolean() ||
            (accessor_enum && *accessor_enum != *accessor)) {
            return diagnostics_.add<DiagnosticKind::UnknownProperty>(forms_.token_span(value),
                                                                     "enum-accessor");
        }

        accessor_enum = *accessor;
        ASSIGN_OR_RETURN(member.accessor_key,
                         forms_.identifier(diagnostics_, parts[1], "accessor enumerator"));
    }

    members.push_back(member);
    return {};
}

auto Interpreter::analyze_record(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    auto const form{module_lookups_.form(symbol)};
    auto const packed{module_lookups_.keyword(symbol) == P::PackedRecord};
    std::vector<RecordMember> members;
    std::optional<TypeId> accessor_enum;
    std::optional<std::uint64_t> invalid_value;
    auto comparison{P::None};
    bool generate_member_names{};
    FormId constructor{};
    KeywordMask seen;
    for (auto child : forms_.children(form).subspan(2)) {
        auto const head{forms_.head_keyword(child)};
        if (head == P::Member) {
            RETURN_IF_ERROR(analyze_record_member(context, child, packed, accessor_enum, members));
            continue;
        }
        if (!packed && head == P::Constructor) {
            if (constructor.is_valid()) {
                return err<Result>(diagnostics_.add<DiagnosticKind::DuplicateRecordConstructor>(
                    forms_.token_span(child)));
            }

            constructor = child;
            continue;
        }

        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Comparison:
                ASSIGN_OR_RETURN(comparison,
                                 keyword(value, "record comparison", is_schema_comparison));
                if (comparison == P::None) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedEqualityOrThreeWay>(
                        forms_.token_span(value)));
                }
                break;
            case P::InvalidValue: {
                auto const purpose{"invalid value"};
                auto number{integer(context, value, purpose)};
                RETURN_IF_ERROR(number);
                if (number->negative) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::RequiresANonnegativeIntegerGot>(
                            forms_.span(value), purpose, number->magnitude));
                }

                invalid_value = number->magnitude;
                break;
            }
            case P::GenerateMemberNames:
                ASSIGN_OR_RETURN(generate_member_names,
                                 boolean(context, value, "generate-member-names"));
                break;
            default:
                return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }
    }

    auto const record_id{graph.register_type(TypeKind::Record, module_lookups_.name(symbol))};
    auto& records{graph.records_};
    auto const row{record_id.record().value()};
    records.packed[row] = packed;
    records.comparison[row] = comparison;
    records.invalid_value[row] = invalid_value;
    records.generate_member_names[row] = generate_member_names;
    records.accessor_enum[row] = accessor_enum;

    auto const start{records.member_name.size()};
    for (auto const& member : members) {
        records.member_name.push_back(member.name);
        records.member_type.push_back(member.type);
        records.member_accessor_key.push_back(member.accessor_key);
        records.member_initializer.push_back(member.initializer);
    }

    records.member_ranges[row] = declaration_range(start, records.member_name.size());
    if (!packed) {
        RETURN_IF_ERROR(analyze_constructor(record_id, constructor));
    }

    RETURN_IF_ERROR(resolve_record(record_id));
    RETURN_IF_ERROR(resolve_width(record_id));
    return ok<Result>(record_id);
}

auto Interpreter::analyze_integer_code(EvalContext& context, FormId form) -> ErrorOr<NamedCode> {
    using Result = ErrorOr<NamedCode>;

    auto args{operands(form, P::Code, 1)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, args->front(), "integer code name")};
    RETURN_IF_ERROR(name);

    std::optional<PackedIntegerValue> value;
    for (auto child : args->subspan(1)) {
        if (property_keyword(tokens_, forms_, child) != P::Value) {
            return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }
        if (value) {
            return err<Result>(duplicate_property(diagnostics_, tokens_, forms_, child));
        }

        ASSIGN_OR_RETURN(value, integer(context, forms_.children(child)[1], "integer code value"));
    }

    if (!value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MissingRequiredProperty>(
            forms_.token_span(form), P::Value));
    }

    return ok<Result>(NamedCode{*name, *value});
}

auto Interpreter::analyze_integer_scalar(EvalContext& context, ModuleSymbolId symbol)
    -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    auto const form{module_lookups_.form(symbol)};
    std::optional<BitWidth> bit_width;
    bool signedness{};
    std::optional<PackedIntegerValue> lower;
    std::optional<PackedIntegerValue> upper;
    std::vector<NamedCode> named_codes;
    KeywordMask seen;
    for (auto child : forms_.children(form).subspan(2)) {
        if (forms_.head_keyword(child) == P::Code) {
            ASSIGN_OR_RETURN(named_codes.emplace_back(), analyze_integer_code(context, child));
            continue;
        }

        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::BitWidth:
                ASSIGN_OR_RETURN(bit_width, width(context, value, "integer scalar bit width"));
                break;
            case P::Signed:
                ASSIGN_OR_RETURN(signedness, boolean(context, value, "signed"));
                break;
            case P::Minimum:
                ASSIGN_OR_RETURN(lower, integer(context, value, "integer minimum"));
                break;
            case P::Maximum:
                ASSIGN_OR_RETURN(upper, integer(context, value, "integer maximum"));
                break;
            default:
                return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }
    }

    auto const span{forms_.token_span(form)};
    auto const ctx{"Integer scalar"};
    if (!bit_width && (!lower || !upper)) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::IntegerScalarRequiresBitWidthOrBothMinimumAndMaximum>(
                span));
    }

    auto const defaults{integer_range(bit_width ? bit_width->value() : 64U, signedness)};
    auto const minimum_value{lower.value_or(defaults.min)};
    auto const maximum_value{upper.value_or(defaults.max)};
    if (maximum_value < minimum_value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MinimumExceedsMaximum>(span, ctx));
    }

    if (!signedness && minimum_value.negative) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::UnsignedDomainContainsANegativeValue>(span, ctx));
    }

    auto required_minimum{minimum_value};
    auto required_maximum{maximum_value};
    std::set<StringId> code_names;
    std::set<PackedIntegerValue> code_values;

    for (auto const& [name, value] : named_codes) {
        auto const code_context{std::format("{} code '{}'", ctx, strings_.view(name))};

        if (!code_names.insert(name).second) {
            return err<Result>(diagnostics_.add<DiagnosticKind::HasDuplicateCode>(span, ctx, name));
        }

        if (!code_values.insert(value).second) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::HasDuplicateCodeValue>(span, ctx, value));
        }

        if (!signedness && value.negative) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::IsNegativeInAnUnsignedDomain>(span, code_context));
        }

        required_minimum = std::min(required_minimum, value);
        required_maximum = std::max(required_maximum, value);
    }

    auto const minimum_bits{
        minimum_packed_integer_bits(required_minimum, required_maximum, signedness)};
    if (!minimum_bits.has_value()) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::DomainDoesNotFitTheSupported164BitRange>(span, ctx));
    }

    if (bit_width.has_value() && bit_width->value() < *minimum_bits) {
        return err<Result>(diagnostics_.add<DiagnosticKind::BitWidthIsSmallerThanTheRequiredBits>(
            span, ctx, bit_width->value(), *minimum_bits));
    }

    auto const effective{bit_width.value_or(BitWidth{*minimum_bits})};
    auto const range{integer_range(effective.value(), signedness)};
    auto start{minimum_value};
    auto end{maximum_value};

    for (auto value : code_values) {
        if (consecutive(end, value)) {
            end = value;
        }
    }

    for (auto value : code_values | std::views::reverse) {
        if (consecutive(value, start)) {
            start = value;
        }
    }

    auto const base{signedness ? TypeId::make_signed_integer(effective)
                               : TypeId::make_unsigned_integer(effective)};
    auto const covers_encoding{range.min == start && range.max == end};

    auto const type{graph.register_type(TypeKind::IntegerScalar, module_lookups_.name(symbol))};
    auto const row{type.integer_scalar().value()};
    auto& domains{graph.integer_scalars_};

    domains.base_types.push_back(base);
    domains.minimum_value.push_back(minimum_value);
    domains.maximum_value.push_back(maximum_value);
    domains.named_codes.emplace_back();
    domains.named_codes.set(row, named_codes);
    domains.covers_encoding.push_back(covers_encoding);

    return ok<Result>(type);
}

auto Interpreter::analyze_floating_point(ModuleSymbolId symbol) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    auto const form{module_lookups_.form(symbol)};
    std::optional<P> value;
    for (auto child : forms_.children(form).subspan(2)) {
        if (property_keyword(tokens_, forms_, child) != P::Format) {
            return err<Result>(unexpected_child(diagnostics_, tokens_, forms_, child));
        }

        if (value) {
            return err<Result>(duplicate_property(diagnostics_, tokens_, forms_, child));
        }

        ASSIGN_OR_RETURN(
            value,
            keyword(forms_.children(child)[1], "floating-point format", is_schema_float_format));
    }

    if (!value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MissingRequiredProperty>(
            forms_.token_span(form), P::Format));
    }

    auto const format{*value == P::Ieee754Binary32 ? FloatingPointFormat::Ieee754Binary32
                                                   : FloatingPointFormat::Ieee754Binary64};
    auto const type{
        graph.register_type(TypeKind::FloatingPointScalar, module_lookups_.name(symbol))};
    graph.floating_point_base_types_.push_back(TypeId::make_floating_point(format));
    return ok<Result>(type);
}

/* **************************************** */
// Enum and record resolution
/* **************************************** */
auto Interpreter::resolve_enum(TypeId id, TypeId owner, std::optional<std::uint8_t> requested_width)
    -> DiagnosticId {
    auto& enums{graph.enums_};
    auto const values{enums.values(id)};
    auto const row{id.enumeration().value()};
    auto const enum_array{enums.enum_array[row]};

    auto const name{graph.name(id)};
    auto const ctx{std::format("Enum '{}'", strings_.view(name))};

    std::size_t ordinal{};
    auto const helpers{enums.helpers[row]};
    auto const serialized{std::ranges::contains(helpers, LanguageKeyword::ToSerializedString) ||
                          std::ranges::contains(helpers, LanguageKeyword::TryParseSerialized)};

    if (values.empty()) {
        return diagnostics_.add<DiagnosticKind::MustHaveValues>({}, ctx);
    }

    auto const& codes{enums.enumerator_code};
    auto minimum{codes[values.front()]};
    auto maximum{minimum};
    std::size_t distinct_count{};

    for (auto const value : values) {
        auto const key{enums.enumerator_name[value]};
        auto const code{enums.enumerator_code[value]};

        auto const previous{std::views::iota(values.front(), value)};
        if (std::ranges::contains(
                previous, key, [&](std::uint32_t prior) { return enums.enumerator_name[prior]; })) {
            return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>({}, ctx, key);
        }

        if (enum_array && code != SignedMagnitude{ordinal}) {
            return diagnostics_
                .add<DiagnosticKind::EnumArrayEnumValueMustHaveTheZeroBasedContiguous>(
                    {}, name, key, ordinal);
        }

        if (auto const label{enums.enumerator_serialized_name[value]}; label.value) {
            if (std::ranges::contains(previous, label, [&](std::uint32_t prior) {
                    return enums.enumerator_serialized_name[prior];
                })) {
                return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                    {}, ctx + " serialized names", label);
            }
        } else if (serialized) {
            return diagnostics_.add<DiagnosticKind::ValueRequiresASerializedName>({}, ctx, key);
        }

        auto const groups{enums.enumerator_groups[value]};
        auto const group_count{groups.size()};

        for (std::size_t index{}; index < group_count; ++index) {
            auto const group{groups[index]};

            if (std::ranges::contains(groups.first(index), group)) {
                return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                    {}, ctx + " enumerator groups", group);
            }
        }

        auto const alias{
            std::ranges::find(previous, code, [&](std::uint32_t prior) { return codes[prior]; })};
        if (alias == previous.end()) {
            ++distinct_count;
        } else if (!std::ranges::is_permutation(groups, enums.enumerator_groups[*alias])) {
            return diagnostics_
                .add<DiagnosticKind::AliasesWithTheSameNumericValueMustHaveIdenticalGroups>({},
                                                                                            ctx);
        }

        minimum = std::min(minimum, code);
        maximum = std::max(maximum, code);
        ++ordinal;
    }

    auto const unique_codes{distinct_count == values.size()};
    auto const required{minimum_packed_integer_bits(minimum, maximum, minimum.negative)};
    if (!required) {
        return diagnostics_.add<DiagnosticKind::EnumDomainOverflow>({}, ctx);
    }

    if (requested_width && *requested_width < *required) {
        return diagnostics_.add<DiagnosticKind::InsufficientEnumBitWidth>(
            {}, name, *required, *requested_width);
    }

    enums.signedness[row] = minimum.negative;
    graph.bit_widths_[id.kind()][row] = requested_width.value_or(*required);

    auto const requests_{enums.contiguous_groups[row]};
    std::size_t index{};
    for (auto key : requests_) {
        auto const context{std::format("{} contiguous group '{}'", ctx, strings_.view(key))};
        auto const members{enums.distinct_members(id, key)};
        if (members.empty()) {
            return diagnostics_.add<DiagnosticKind::IsUnknown>({}, context);
        }

        if (std::ranges::contains(requests_.first(index), key)) {
            return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                {}, ctx + " contiguous groups", key);
        }
        ++index;

        auto const count{members.size()};
        for (std::size_t i{1}; i < count; ++i) {
            if (!consecutive(codes[members[i - 1]], codes[members[i]])) {
                return diagnostics_.add<DiagnosticKind::HasAGapInItsNumericValues>({}, context);
            }
        }
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::Formatter) &&
        !std::ranges::contains(helpers, lispb::LanguageKeyword::ToString)) {
        return diagnostics_.add<DiagnosticKind::EnumFormatterRequiresTheToStringHelper>({}, name);
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::CycleNext) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::CyclePrevious)) {
        if (!unique_codes) {
            return diagnostics_
                .add<DiagnosticKind::EnumCyclingRequiresRealValuesWithKnownUniqueCodes>({}, ctx);
        }
    }

    auto const has_string_lookup{
        std::ranges::contains(helpers, lispb::LanguageKeyword::ToString) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::ToDisplayString) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::ToSerializedString)};
    if (has_string_lookup && !unique_codes) {
        return diagnostics_.add<DiagnosticKind::EnumStringConversionsRequireKnownUniqueCodes>({},
                                                                                              name);
    }

    if (owner.kind() == TypeKind::TaggedUnion && (!unique_codes || minimum.negative)) {
        return diagnostics_.add<DiagnosticKind::TaggedUnionNeedsUniqueNonnegativeNumericTagCodes>(
            {}, graph.name(owner));
    }

    if (!minimum.negative && maximum.magnitude - minimum.magnitude == distinct_count - 1) {
        enums.contiguous[row] = ioj::MinMax<std::uint64_t>{minimum.magnitude, maximum.magnitude};
    }

    return {};
}

auto Interpreter::resolve_record(TypeId record) -> DiagnosticId {
    auto const& records{graph.records_};
    auto const row{record.record().value()};
    auto const record_name{graph.name(record)};

    std::set<SignedMagnitude> keys;

    auto const start{records.member_ranges[row].start()};
    for (auto const member : records.members(record)) {
        auto const previous{std::span{records.member_name}.subspan(start, member - start)};
        if (std::ranges::contains(previous, records.member_name[member])) {
            return diagnostics_.add<DiagnosticKind::RecordHasAmbiguousField>(
                {}, record_name, records.member_name[member]);
        }

        if (auto const key{records.member_accessor_key[member]}; key.value) {
            auto const ctx{std::format("Record '{}' member '{}'",
                                       strings_.view(record_name),
                                       strings_.view(records.member_name[member]))};
            auto const type{*records.accessor_enum[row]};
            if (type.kind() != TypeKind::Enumeration) {
                return diagnostics_.add<DiagnosticKind::EnumAccessorRequiresADeclaredEnum>({}, ctx);
            }

            auto const& enums{graph.enums_};
            auto const values{enums.values(type)};
            auto const it{std::ranges::find(
                values, key, [&](std::uint32_t id) { return enums.enumerator_name[id]; })};
            if (it == values.end()) {
                return diagnostics_.add<DiagnosticKind::UnknownAccessorEnumerator>({}, ctx, key);
            }

            auto const enumerator{*it};
            if (!keys.insert(enums.enumerator_code[enumerator]).second) {
                return diagnostics_.add<DiagnosticKind::DuplicateEnumAccessorKey>({}, ctx, key);
            }
        }
    }

    return {};
}

auto Interpreter::analyze_constructor(TypeId record, FormId constructor) -> DiagnosticId {
    using Result = DiagnosticId;
    auto& records{graph.records_};
    auto const inferred{!constructor.is_valid()};
    auto const arguments{inferred ? std::span<FormId const>{}
                                  : forms_.children(constructor).subspan(1)};
    bool all{};
    if (arguments.size() == 1 && forms_.head_keyword(arguments.front()) == LanguageKeyword::Quote) {
        auto const quoted{forms_.children(arguments.front())};
        all = quoted.size() == 2 && quoted[1].kind() == FormKind::Symbol &&
              tokens_.keyword(forms_.token(quoted[1])) == LanguageKeyword::All;
    }

    auto const members{records.members(record)};
    std::vector<std::uint32_t> selected;
    if (!inferred && !all) {
        for (auto const form : arguments) {
            auto const span{forms_.token_span(form)};
            auto const key{forms_.identifier(diagnostics_, form, "constructor argument")};
            RETURN_IF_ERROR(key);

            auto const member{std::ranges::find(
                members, *key, [&](std::uint32_t id) { return records.member_name[id]; })};
            if (member == members.end()) {
                return diagnostics_.add<DiagnosticKind::UnknownConstructorMember>(
                    span, graph.name(record), *key);
            }

            if (std::ranges::contains(selected, *member)) {
                return diagnostics_.add<DiagnosticKind::DuplicateConstructorArgument>(span);
            }

            selected.push_back(*member);
        }
    }

    for (auto const member : members) {
        auto const absent{records.member_initializer[member].kind == InitializerKind::absent};
        if (all || (inferred && absent)) {
            selected.push_back(member);
        } else if (absent && !std::ranges::contains(selected, member)) {
            return diagnostics_.add<DiagnosticKind::OmittedMemberRequiresInitializer>(
                forms_.token_span(constructor), graph.name(record), records.member_name[member]);
        }
    }

    records.constructor_members.set(record.record().value(), selected);
    return {};
}

/* **************************************** */
// Declaration validation and logical widths
/* **************************************** */
auto Interpreter::validate_enum_array(TypeId array) -> DiagnosticId {
    auto const& arrays{graph.enum_arrays_};
    auto const context{std::format("Enum-array '{}'", strings_.view(graph.name(array)))};

    auto const row{array.enum_array().value()};
    auto const index{arrays.index_type[row]};
    if (index.kind() != TypeKind::Enumeration ||
        !graph.enums_.enum_array[index.enumeration().value()]) {
        return diagnostics_.add<DiagnosticKind::IndexMustBeAnEnumWithEnumArrayTrue>({}, context);
    }

    if (arrays.value_type[row].kind() == TypeKind::EnumArray) {
        return diagnostics_.add<DiagnosticKind::CannotContainAnotherEnumArray>({}, context);
    }

    return {};
}

auto Interpreter::resolve_table(TypeId type) -> DiagnosticId {
    auto const& soas{graph.soas_};
    auto const start{soas.member_ranges[type.table().value()].start()};
    for (auto member : soas.members(type)) {
        auto const name{soas.column_name[member]};
        auto const previous{std::span{soas.column_name}.subspan(start, member - start)};
        if (std::ranges::contains(previous, name)) {
            return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                {}, std::format("Table '{}' columns", strings_.view(graph.name(type))), name);
        }
    }

    std::set<std::string> paths;
    return soas.visit_names(strings_, type, [&](std::string const& name) -> DiagnosticId {
        if (!paths.insert(name).second) {
            return diagnostics_.add<DiagnosticKind::SingleAllocationFlattenedLeafNameCollision>(
                {}, name);
        }
        return {};
    });
}

auto Interpreter::resolve_width(TypeId type) -> DiagnosticId {
    auto const row{type.metadata_row()};
    auto& width{graph.bit_widths_[type.kind()][row]};

    switch (type.kind()) {
        case TypeKind::Record: {
            for (auto member : graph.records_.members(type)) {
                auto const bits{graph.bit_width(graph.records_.member_type[member])};
                if (!bits || bits > std::numeric_limits<TypeBitWidth>::max() - width) {
                    width = 0;
                    break;
                }
                width += bits;
            }

            if (!width && graph.records_.packed[row]) {
                return diagnostics_.add<DiagnosticKind::PackedProjectionHasNoFixedWidthEncoding>(
                    {}, graph.name(type));
            }
            break;
        }
        case TypeKind::TaggedUnion: {
            auto const& unions{graph.tagged_unions_};
            TypeBitWidth payload{};
            auto const cases{unions.cases(type)};
            auto const count{cases.size()};
            for (std::size_t i{}; i < count; ++i) {
                if (!cases[i]) {
                    continue;
                }

                auto const bits{graph.bit_width(*cases[i])};
                if (!bits) {
                    auto const value{graph.enums_.values(unions.tags[row])[i]};
                    return diagnostics_
                        .add<DiagnosticKind::TaggedUnionPayloadHasNoFixedWidthEncoding>(
                            {}, graph.enums_.enumerator_name[value], graph.name(type));
                }

                payload = std::max(payload, bits);
            }

            auto const tag{graph.bit_width(unions.tags[row])};
            if (payload > 64 - tag) {
                return diagnostics_
                    .add<DiagnosticKind::TaggedUnionDiscriminatorAndPayloadExceedTheEncoding>(
                        {}, graph.name(type));
            }
            width = static_cast<TypeBitWidth>(tag + payload);
            break;
        }
        default:
            std::unreachable();
    }
    return {};
}

/* **************************************** */
// Export configuration
/* **************************************** */
namespace {
template <typename T>
auto append_config(std::vector<T>& column, T value) -> Index<T> {
    auto const row{column.size()};
    assert(std::in_range<std::uint32_t>(row));
    column.push_back(std::move(value));
    return Index<T>{static_cast<std::uint32_t>(row)};
}

template <typename T>
auto store_config(Exprs& exprs, FormId form, BuiltinFunction op, std::vector<T>& column, T value)
    -> ExprId {
    auto const index{append_config(column, std::move(value))};
    return exprs.add_export_config(form, {op, index.value});
}
}

auto Interpreter::require_operands(FormId form,
                                   BuiltinFunction op,
                                   std::size_t count,
                                   std::size_t required,
                                   bool exact) -> DiagnosticId {
    if (count < required) {
        return diagnostics_.add<DiagnosticKind::ExpectsAtLeastOperandsGot>(
            forms_.span(form), builtin_names_[op], required, count);
    }

    if (exact && count > required) {
        return diagnostics_.add<DiagnosticKind::IncompatibleOperand>(
            forms_.span(form),
            builtin_names_[op],
            std::format("count {} (expected {})", count, required));
    }

    return {};
}

auto Interpreter::incompatible_operand(EvalContext const& context,
                                       BuiltinFunction op,
                                       ExprId id,
                                       FormId form) -> FailureId {
    return diagnostics_.add<DiagnosticKind::IncompatibleOperand>(
        forms_.span(form), builtin_names_[op], spelling(context, id));
}

auto Interpreter::nonempty_string(EvalContext const& context,
                                  BuiltinFunction op,
                                  ExprId id,
                                  FormId form,
                                  std::string_view purpose) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    if (id.kind() != ExprKind::StringLiteral) {
        return err<Result>(incompatible_operand(context, op, id, form));
    }

    auto const text{context.exprs.string(id)};
    if (text == StringId{}) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(forms_.span(form), purpose));
    }

    return ok<Result>(text);
}

auto Interpreter::unique_option(ExportOptions& seen, BuiltinFunction op, FormId form)
    -> DiagnosticId {
    if (seen[op]) {
        return diagnostics_.add<DiagnosticKind::DuplicateExportOption>(forms_.span(form),
                                                                       builtin_names_[op]);
    }

    seen[op] = true;
    return {};
}

auto Interpreter::apply_export_option(EvalContext& context,
                                      FormId form,
                                      BuiltinFunction op,
                                      std::span<ExprId const> arguments) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    RETURN_IF_ERROR(require_operands(form, op, arguments.size(), 1, true));

    auto& exprs{context.exprs};
    auto const argument{arguments.front()};
    auto const source{forms_.children(form)[1]};
    switch (op) {
        case BuiltinFunction::MapHeader:
            RETURN_IF_ERROR(nonempty_string(context, op, argument, source, "map-header"));
            break;
        case BuiltinFunction::Alignment:
            RETURN_IF_ERROR(
                bounded_integer_value(context, argument, source, "mapped record alignment"));
            break;
        case BuiltinFunction::Minimum:
        case BuiltinFunction::Maximum:
            if (argument.kind() != ExprKind::IntegerLiteral && !exprs.is_float(argument)) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::ExpectedANumericBound>(forms_.span(source)));
            }
            break;
        case BuiltinFunction::Positive:
        case BuiltinFunction::Nonnegative:
        case BuiltinFunction::Finite:
        case BuiltinFunction::AllowNone:
            RETURN_IF_ERROR(boolean_value(context, argument, source, to_serialized_string(op)));
            break;
        case BuiltinFunction::Form: {
            if (argument.kind() != ExprKind::Syntax) {
                return err<Result>(incompatible_operand(context, op, argument, source));
            }

            auto const style{keyword(exprs.quoted(argument), "S7 form", is_s7_form)};
            RETURN_IF_ERROR(style);
            return ok<Result>(
                store_config(exprs, form, op, s7_forms_, S7ExportFlags{*style == P::Positional}));
        }
        default:
            std::unreachable();
    }

    auto const value{constants_.add(exprs, argument)};
    return ok<Result>(exprs.add_export_config(form, {op, value.value()}));
}

auto Interpreter::cpp_fragment(EvalContext const& context,
                               BuiltinFunction op,
                               ExprId id,
                               FormId form) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    if (id.kind() != ExprKind::Syntax || context.exprs.quoted(id).kind() != FormKind::RawLiteral) {
        return err<Result>(incompatible_operand(context, op, id, form));
    }

    auto const token{forms_.token(context.exprs.quoted(id))};
    if (tokens_.keyword(token) != P::Cpp) {
        P key;
        switch (op) {
            case BuiltinFunction::Post:
                key = P::Post;
                break;
            case BuiltinFunction::Prelude:
                key = P::Prelude;
                break;
            case BuiltinFunction::Epilogue:
                key = P::Epilogue;
                break;
            default:
                std::unreachable();
        }

        return err<Result>(diagnostics_.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms_.span(form), key, tokens_.tag(strings_, token)));
    }

    return ok<Result>(tokens_.text_id(token));
}

auto Interpreter::apply_export_lines(EvalContext& context,
                                     FormId form,
                                     BuiltinFunction op,
                                     std::span<ExprId const> arguments) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    auto const sources{forms_.children(form).subspan(1)};
    std::vector<StringId> lines;
    auto const count{arguments.size()};
    if (op != BuiltinFunction::ReaderIncludes && count == 1 &&
        arguments.front().kind() == ExprKind::Syntax) {
        ASSIGN_OR_RETURN(lines.emplace_back(),
                         cpp_fragment(context, op, arguments.front(), sources.front()));
    } else {
        lines.reserve(count);
        for (std::size_t i{}; i < count; ++i) {
            auto const argument{arguments[i]};
            if (argument.kind() != ExprKind::StringLiteral) {
                return err<Result>(incompatible_operand(context, op, argument, sources[i]));
            }

            lines.push_back(context.exprs.string(argument));
        }
    }

    return ok<Result>(store_config(context.exprs, form, op, export_lines_, std::move(lines)));
}

/* **************************************** */
// C++ exports
/* **************************************** */
auto Interpreter::append_cpp_declaration(EvalContext const& context,
                                         ExprId id,
                                         FormId form,
                                         std::vector<TypeId>& declarations) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const type{type_value(context, id, form)};
    RETURN_IF_ERROR(type);

    auto const kind{type->kind()};
    if (kind == TypeKind::Boolean || is_fundamental_integer(kind) || is_floating_point(kind)) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.span(form), "C++", graph.name(*type));
    }

    if (kind == TypeKind::TaggedUnion) {
        declarations.push_back(graph.tagged_unions_.tags[type->tagged_union().value()]);
    }

    declarations.push_back(*type);
    return {};
}

auto Interpreter::apply_namespace(EvalContext& context,
                                  FormId form,
                                  std::span<ExprId const> arguments) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    constexpr auto op{BuiltinFunction::Namespace};
    auto const count{arguments.size()};
    RETURN_IF_ERROR(require_operands(form, op, count, 2));

    auto const sources{forms_.children(form).subspan(1)};
    CppNamespace group;
    ASSIGN_OR_RETURN(group.name,
                     nonempty_string(context, op, arguments[0], sources[0], "namespace"));

    for (std::size_t i{1}; i < count; ++i) {
        RETURN_IF_ERROR(
            append_cpp_declaration(context, arguments[i], sources[i], group.declarations));
    }

    return ok<Result>(store_config(context.exprs, form, op, cpp_namespaces_, std::move(group)));
}

auto Interpreter::apply_header(EvalContext& context, FormId form, std::span<ExprId const> arguments)
    -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    constexpr auto op{BuiltinFunction::Header};
    auto const count{arguments.size()};
    RETURN_IF_ERROR(require_operands(form, op, count, 2));

    auto const sources{forms_.children(form).subspan(1)};
    cpp::HeaderRequest request;
    auto& file{request.file};
    ASSIGN_OR_RETURN(file.header,
                     nonempty_string(context, op, arguments[0], sources[0], "header path"));

    ExportOptions seen;
    for (std::size_t i{1}; i < count; ++i) {
        auto const argument{arguments[i]};
        auto const source{sources[i]};
        if (argument.kind() != ExprKind::ExportConfig) {
            if (file.namespace_name.value && argument.kind() == ExprKind::Type) {
                return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
                    forms_.span(source), "C++", "namespace"));
            }

            RETURN_IF_ERROR(
                append_cpp_declaration(context, argument, source, request.declarations));
            continue;
        }

        auto const config{context.exprs.export_config(argument)};
        RETURN_IF_ERROR(unique_option(seen, config.operation, source));
        switch (config.operation) {
            case BuiltinFunction::Namespace: {
                if (!request.declarations.empty()) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
                        forms_.span(source), "C++", "namespace"));
                }

                auto const& group{cpp_namespaces_[config.row]};
                file.namespace_name = group.name;
                request.declarations = group.declarations;
                break;
            }
            case BuiltinFunction::Prelude:
                file.prelude_lines = export_lines_[config.row];
                break;
            case BuiltinFunction::Epilogue:
                file.epilogue_lines = export_lines_[config.row];
                break;
            default:
                return err<Result>(incompatible_operand(context, op, argument, source));
        }
    }

    if (request.declarations.empty()) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::InvalidExport>(forms_.span(form), "C++", "header"));
    }

    return ok<Result>(store_config(context.exprs, form, op, cpp_headers_, std::move(request)));
}

auto Interpreter::apply_map(EvalContext& context, FormId form, std::span<ExprId const> arguments)
    -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    constexpr auto op{BuiltinFunction::Map};
    auto const count{arguments.size()};
    RETURN_IF_ERROR(require_operands(form, op, count, 2));

    auto const sources{forms_.children(form).subspan(1)};
    auto const target{type_value(context, arguments[0], sources[0])};
    RETURN_IF_ERROR(target);
    if (target->kind() == TypeKind::Boolean) {
        return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.span(sources[0]), "C++", graph.name(*target)));
    }

    cpp::Mapping mapping;
    mapping.span = forms_.token_span(form);
    ASSIGN_OR_RETURN(mapping.spelling,
                     nonempty_string(context, op, arguments[1], sources[1], "C++ spelling"));

    ExportOptions seen;
    auto& exprs{context.exprs};
    for (std::size_t i{2}; i < count; ++i) {
        auto const argument{arguments[i]};
        auto const source{sources[i]};
        if (argument.kind() != ExprKind::ExportConfig) {
            return err<Result>(incompatible_operand(context, op, argument, source));
        }

        auto const config{exprs.export_config(argument)};
        RETURN_IF_ERROR(unique_option(seen, config.operation, source));
        switch (config.operation) {
            case BuiltinFunction::MapHeader:
                mapping.header =
                    exprs.string(constants_.materialize(ConstantId{config.row}, exprs));
                break;
            case BuiltinFunction::Alignment: {
                auto const bytes{
                    exprs.integer(constants_.materialize(ConstantId{config.row}, exprs))};
                if (bytes.negative || !std::has_single_bit(bytes.magnitude)) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::InvalidMappedAlignment>(
                        forms_.span(source),
                        graph.name(*target),
                        "expected a positive power of two"));
                }

                mapping.alignment = static_cast<std::size_t>(bytes.magnitude);
                break;
            }
            default:
                return err<Result>(incompatible_operand(context, op, argument, source));
        }
    }

    return ok<Result>(store_config(exprs, form, op, cpp_maps_, CppMap{*target, mapping}));
}

auto Interpreter::apply_post(EvalContext& context, FormId form, std::span<ExprId const> arguments)
    -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    constexpr auto op{BuiltinFunction::Post};
    RETURN_IF_ERROR(require_operands(form, op, arguments.size(), 2, true));

    auto const sources{forms_.children(form).subspan(1)};
    auto const target{type_value(context, arguments[0], sources[0])};
    RETURN_IF_ERROR(target);
    auto const kind{target->kind()};
    if (kind != TypeKind::Record && kind != TypeKind::IntegerScalar &&
        kind != TypeKind::TaggedUnion) {
        return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.span(sources[0]), "C++", graph.name(*target)));
    }

    auto const fragment{cpp_fragment(context, op, arguments[1], sources[1])};
    RETURN_IF_ERROR(fragment);
    return ok<Result>(
        store_config(context.exprs, form, op, cpp_posts_, CppPost{*target, *fragment}));
}

auto Interpreter::apply_export_cpp(EvalContext& context,
                                   FormId form,
                                   std::span<ExprId const> arguments) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    constexpr auto op{BuiltinFunction::ExportCpp};
    auto const count{arguments.size()};
    RETURN_IF_ERROR(require_operands(form, op, count, 1));

    auto const sources{forms_.children(form).subspan(1)};
    for (std::size_t i{}; i < count; ++i) {
        auto const argument{arguments[i]};
        if (argument.kind() != ExprKind::ExportConfig) {
            return err<Result>(incompatible_operand(context, op, argument, sources[i]));
        }

        auto const config{context.exprs.export_config(argument)};
        switch (config.operation) {
            case BuiltinFunction::Map: {
                auto const& value{cpp_maps_[config.row]};
                requests.mappings.emplace(value.target, value.mapping);
                break;
            }
            case BuiltinFunction::Header:
                requests.headers.push_back(cpp_headers_[config.row]);
                break;
            case BuiltinFunction::Post: {
                auto const& post{cpp_posts_[config.row]};
                requests.post_targets.push_back(post.target);
                requests.post_fragments.push_back(post.fragment);
                break;
            }
            default:
                return err<Result>(incompatible_operand(context, op, argument, sources[i]));
        }
    }

    return ok<Result>(context.exprs.add_export_cpp(form));
}

/* **************************************** */
// S7 exports
/* **************************************** */
auto Interpreter::validate_enum_array_keys(TypeId enumeration) -> DiagnosticId {
    auto const& enums{graph.enums_};
    auto const values{enums.values(enumeration)};
    for (auto value : values) {
        auto const name{enums.spelling(value)};
        auto const key{strings_.view(name)};
        if (key.empty() ||
            key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                std::string_view::npos) {
            return diagnostics_.add<DiagnosticKind::InvalidS7FieldName>({}, name);
        }

        auto const previous{std::views::iota(values.front(), value)};
        if (std::ranges::contains(
                previous, name, [&](std::uint32_t prior) { return enums.spelling(prior); })) {
            return diagnostics_.add<DiagnosticKind::DuplicateS7FieldName>({}, name);
        }
    }

    return {};
}

auto Interpreter::apply_s7_field(EvalContext& context,
                                 FormId form,
                                 std::span<ExprId const> arguments) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    constexpr auto op{BuiltinFunction::Field};
    auto const count{arguments.size()};
    RETURN_IF_ERROR(require_operands(form, op, count, 1));

    auto& exprs{context.exprs};
    auto const sources{forms_.children(form).subspan(1)};
    if (arguments[0].kind() != ExprKind::Syntax) {
        return err<Result>(incompatible_operand(context, op, arguments[0], sources[0]));
    }

    S7Field field;
    field.form = form;
    ASSIGN_OR_RETURN(field.name,
                     forms_.identifier(diagnostics_, exprs.quoted(arguments[0]), "S7 field"));

    ExportOptions seen;
    for (std::size_t i{1}; i < count; ++i) {
        auto const argument{arguments[i]};
        auto const source{sources[i]};
        if (argument.kind() != ExprKind::ExportConfig) {
            return err<Result>(incompatible_operand(context, op, argument, source));
        }

        auto const config{exprs.export_config(argument)};
        RETURN_IF_ERROR(unique_option(seen, config.operation, source));
        auto const flag = [&] {
            return exprs.boolean(constants_.materialize(ConstantId{config.row}, exprs));
        };
        switch (config.operation) {
            case BuiltinFunction::Minimum:
                field.minimum = Index<ConstantId>{config.row};
                break;
            case BuiltinFunction::Maximum:
                field.maximum = Index<ConstantId>{config.row};
                break;
            case BuiltinFunction::Positive:
                field.flags.set_positive(flag());
                break;
            case BuiltinFunction::Nonnegative:
                field.flags.set_nonnegative(flag());
                break;
            case BuiltinFunction::Finite:
                field.flags.set_finite(flag());
                break;
            case BuiltinFunction::AllowNone:
                field.flags.set_allow_none(flag());
                break;
            default:
                return err<Result>(incompatible_operand(context, op, argument, source));
        }
    }

    return ok<Result>(store_config(exprs, form, op, s7_fields_, field));
}

auto Interpreter::resolve_s7_field(S7Type& type, Index<S7Field> index) -> DiagnosticId {
    auto const& field{s7_fields_[index.value]};
    auto const& records{graph.records_};
    auto const members{records.members(type.target)};
    auto const member{std::ranges::find(
        members, field.name, [&](std::uint32_t id) { return records.member_name[id]; })};
    if (member == members.end()) {
        return diagnostics_.add<DiagnosticKind::InvalidS7FieldName>(forms_.token_span(field.form),
                                                                    field.name);
    }

    if (field.minimum == Index<ConstantId>{} && field.maximum == Index<ConstantId>{} &&
        field.flags == S7FieldFlags{}) {
        return {};
    }

    if (std::ranges::contains(type.fields, *member, &ResolvedS7Field::member)) {
        return diagnostics_.add<DiagnosticKind::DuplicateS7FieldName>(forms_.token_span(field.form),
                                                                      field.name);
    }

    type.fields.push_back({*member, index});
    return {};
}

auto Interpreter::s7_target(EvalContext const& context, ExprId id, FormId form) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;
    auto const type{type_value(context, id, form)};
    RETURN_IF_ERROR(type);

    if (type->kind() == TypeKind::EnumArray) {
        RETURN_IF_ERROR(
            validate_enum_array_keys(graph.enum_arrays_.index_type[type->enum_array().value()]));
    } else if (type->kind() != TypeKind::Record || graph.records_.packed[type->record().value()]) {
        return err<Result>(diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.span(form), "S7", graph.name(*type)));
    }

    return type;
}

auto Interpreter::apply_s7_type(EvalContext& context,
                                FormId form,
                                std::span<ExprId const> arguments) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    constexpr auto op{BuiltinFunction::S7Type};
    auto const count{arguments.size()};
    RETURN_IF_ERROR(require_operands(form, op, count, 1));

    auto const sources{forms_.children(form).subspan(1)};
    S7Type type;
    ASSIGN_OR_RETURN(type.target, s7_target(context, arguments[0], sources[0]));

    ExportOptions seen;
    for (std::size_t i{1}; i < count; ++i) {
        auto const argument{arguments[i]};
        auto const source{sources[i]};
        if (type.target.kind() == TypeKind::EnumArray ||
            argument.kind() != ExprKind::ExportConfig) {
            return err<Result>(incompatible_operand(context, op, argument, source));
        }

        auto const config{context.exprs.export_config(argument)};
        if (config.operation == BuiltinFunction::Field) {
            RETURN_IF_ERROR(resolve_s7_field(type, Index<S7Field>{config.row}));
            continue;
        }

        RETURN_IF_ERROR(unique_option(seen, config.operation, source));
        switch (config.operation) {
            case BuiltinFunction::Form:
                type.flags = s7_forms_[config.row];
                break;
            case BuiltinFunction::ReaderIncludes:
                type.includes = export_lines_[config.row];
                break;
            default:
                return err<Result>(incompatible_operand(context, op, argument, source));
        }
    }

    return ok<Result>(store_config(context.exprs, form, op, s7_types_, std::move(type)));
}

auto Interpreter::apply_s7_group(EvalContext& context,
                                 FormId form,
                                 BuiltinFunction op,
                                 std::span<ExprId const> arguments) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;
    auto const constructors{op == BuiltinFunction::Constructors};
    auto const count{arguments.size()};
    RETURN_IF_ERROR(require_operands(form, op, count, constructors ? 2u : 1u));

    auto const sources{forms_.children(form).subspan(1)};
    S7Group group;
    if (constructors) {
        ASSIGN_OR_RETURN(
            group.path,
            nonempty_string(context, op, arguments[0], sources[0], "constructors path"));
    }

    for (std::size_t i{constructors ? 1u : 0u}; i < count; ++i) {
        auto const argument{arguments[i]};
        if (argument.kind() == ExprKind::ExportConfig) {
            auto const config{context.exprs.export_config(argument)};
            if (config.operation != BuiltinFunction::S7Type) {
                return err<Result>(incompatible_operand(context, op, argument, sources[i]));
            }

            group.types.push_back(Index<S7Type>{config.row});
            continue;
        }

        S7Type type;
        ASSIGN_OR_RETURN(type.target, s7_target(context, argument, sources[i]));
        group.types.push_back(append_config(s7_types_, std::move(type)));
    }

    return ok<Result>(store_config(context.exprs, form, op, s7_groups_, std::move(group)));
}

static auto compare_integer_to_float(SignedMagnitude integer, double float_value)
    -> std::strong_ordering {
    if (integer.negative != (float_value < 0)) {
        return (float_value < 0) <=> integer.negative;
    }

    auto const magnitude{std::abs(float_value)};
    auto order{std::strong_ordering::less};

    if (magnitude < 0x1p64) {
        order = integer.magnitude <=> static_cast<std::uint64_t>(magnitude);
        if (order == 0 && std::trunc(magnitude) != magnitude) {
            order = std::strong_ordering::less;
        }
    }

    return integer.negative ? 0 <=> order : order;
}

static auto bound_exceeds(InitializerValues const& bounds, Initializer minimum, Initializer maximum)
    -> bool {
    if (minimum.kind == InitializerKind::integer) {
        auto const value{bounds.integers[minimum.index]};
        return maximum.kind == InitializerKind::integer
                 ? value > bounds.integers[maximum.index]
                 : compare_integer_to_float(value, bounds.float64_values[maximum.index]) > 0;
    }

    auto const value{bounds.float64_values[minimum.index]};
    return maximum.kind == InitializerKind::float64
             ? value > bounds.float64_values[maximum.index]
             : compare_integer_to_float(bounds.integers[maximum.index], value) < 0;
}

auto Interpreter::bind_s7_field(EvalContext& context, FormId form, std::size_t start)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Field, 1)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, args->front(), "S7 field")};
    RETURN_IF_ERROR(name);

    auto const& records{graph.records_};
    auto const members{records.members(exports.types.back())};
    auto const member{std::ranges::find(
        members, *name, [&](std::uint32_t id) { return records.member_name[id]; })};
    if (member == members.end()) {
        return diagnostics_.add<DiagnosticKind::InvalidS7FieldName>(forms_.token_span(form), *name);
    }

    auto bound = [&](FormId operand) -> ErrorOr<Initializer> {
        using Result = ErrorOr<Initializer>;

        ExprId id;
        ASSIGN_OR_RETURN(id, eval(context, operand));

        if (context.exprs.is_float(id)) {
            auto& values{exports.bounds.float64_values};
            auto const index{static_cast<std::uint32_t>(values.size())};
            values.push_back(context.exprs.float_as_double(id));
            return ok<Result>(Initializer{InitializerKind::float64, index});
        }

        if (id.kind() != ExprKind::IntegerLiteral) {
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedANumericBound>(
                forms_.token_span(operand)));
        }

        auto const integer{context.exprs.integer(id)};
        if (integer.negative && !packed_integer_fits(integer, 64, true)) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::S7IntegerBoundIsBelowTheSigned64BitRange>(
                    forms_.token_span(operand)));
        }

        auto& values{exports.bounds.integers};
        auto const index{static_cast<std::uint32_t>(values.size())};
        values.push_back(integer);
        return ok<Result>(Initializer{InitializerKind::integer, index});
    };

    S7FieldFlags flags{};
    Initializer minimum;
    Initializer maximum;
    KeywordMask seen;
    for (auto child : args->subspan(1)) {
        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        bool flag{};
        switch (*key) {
            case P::Minimum:
                ASSIGN_OR_RETURN(minimum, bound(value));
                break;
            case P::Maximum:
                ASSIGN_OR_RETURN(maximum, bound(value));
                break;
            case P::Positive:
                ASSIGN_OR_RETURN(flag, boolean(context, value, "positive"));
                flags.set_positive(flag);
                break;
            case P::Nonnegative:
                ASSIGN_OR_RETURN(flag, boolean(context, value, "nonnegative"));
                flags.set_nonnegative(flag);
                break;
            case P::Finite:
                ASSIGN_OR_RETURN(flag, boolean(context, value, "finite"));
                flags.set_finite(flag);
                break;
            case P::AllowNone:
                ASSIGN_OR_RETURN(flag, boolean(context, value, "allow-none"));
                flags.set_allow_none(flag);
                break;
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    auto const has_minimum{minimum.kind != InitializerKind::absent};
    auto const has_maximum{maximum.kind != InitializerKind::absent};
    if (!has_minimum && !has_maximum && flags == S7FieldFlags{}) {
        return {};
    }
    if (has_minimum && has_maximum && bound_exceeds(exports.bounds, minimum, maximum)) {
        return diagnostics_.add<DiagnosticKind::S7FieldMinimumExceedsMaximum>(
            forms_.token_span(form));
    }

    if (std::ranges::contains(std::span{exports.field_member}.subspan(start), *member)) {
        return diagnostics_.add<DiagnosticKind::DuplicateS7FieldName>(forms_.token_span(form),
                                                                      *name);
    }

    exports.field_member.push_back(*member);
    exports.field_flags.push_back(flags);
    exports.field_minimum.push_back(minimum);
    exports.field_maximum.push_back(maximum);
    return {};
}

auto Interpreter::bind_s7_type(EvalContext& context, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const list{form.kind() == FormKind::List};
    auto const children{list ? forms_.children(form) : std::span<FormId const>{}};
    if (list && children.empty()) {
        return diagnostics_.add<DiagnosticKind::NestedDeclarationMustBeginWithASymbol>(
            forms_.token_span(form));
    }

    auto const wrapper{children.size() == 1 ||
                       (children.size() > 1 && children[1].kind() == FormKind::List &&
                        (forms_.head_keyword(children[1]) == P::Field ||
                         property_key(tokens_, forms_, forms_.children(children[1]))))};
    auto type{evaluate_type(context, wrapper ? children.front() : form)};
    RETURN_IF_ERROR(type);

    auto const array{type->kind() == TypeKind::EnumArray};
    if (!array &&
        (type->kind() != TypeKind::Record || graph.records_.packed[type->record().value()])) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.token_span(form), "S7", graph.name(*type));
    }
    if (exports.find(*type)) {
        return diagnostics_.add<DiagnosticKind::DuplicateExport>(
            forms_.token_span(form), "S7", graph.name(*type));
    }
    if (array) {
        RETURN_IF_ERROR(
            validate_enum_array_keys(graph.enum_arrays_.index_type[type->enum_array().value()]));
    }

    auto const start{exports.field_member.size()};
    auto const row{static_cast<std::uint32_t>(exports.types.size())};
    exports.types.push_back(*type);
    detail::append_defaults(exports.flags, exports.reader_includes);
    if (wrapper) {
        KeywordMask seen;
        for (auto child : children.subspan(1)) {
            if (array) {
                return unexpected_child(diagnostics_, tokens_, forms_, child);
            }
            if (forms_.head_keyword(child) == P::Field) {
                RETURN_IF_ERROR(bind_s7_field(context, child, start));
                continue;
            }

            auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
            RETURN_IF_ERROR(key);
            auto const operand{forms_.children(child)[1]};
            switch (*key) {
                case P::Form: {
                    ExprId value;
                    ASSIGN_OR_RETURN(value, eval(context, operand));

                    if (value.kind() != ExprKind::Syntax) {
                        return diagnostics_.add<DiagnosticKind::UnknownKeyword>(
                            forms_.token_span(operand),
                            "S7 form",
                            tokens_.text_id(forms_.token(operand)));
                    }

                    auto style{keyword(context.exprs.quoted(value), "S7 form", is_s7_form)};
                    RETURN_IF_ERROR(style);
                    exports.flags[row].set_positional(*style == P::Positional);
                    break;
                }
                case P::ReaderIncludes: {
                    auto includes{string_list(operand, *key)};
                    RETURN_IF_ERROR(includes);
                    exports.reader_includes.set(row, *includes);
                    break;
                }
                default:
                    return unexpected_child(diagnostics_, tokens_, forms_, child);
            }
        }
    }

    exports.field_ranges.push_back(declaration_range(start, exports.field_member.size()));
    return {};
}

auto Interpreter::analyze_s7(EvalContext& context, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto request : forms_.children(form).subspan(1)) {
        auto const head{forms_.head_keyword(request)};
        if (head != P::Constructors && head != P::Readers) {
            return unexpected_child(diagnostics_, tokens_, forms_, request);
        }

        auto const constructors{head == P::Constructors};
        auto args{operands(request, *head, constructors ? 2u : 1u)};
        RETURN_IF_ERROR(args);
        auto entries{*args};
        if (constructors) {
            auto path{forms_.text_id(diagnostics_, entries.front(), "constructors path")};
            RETURN_IF_ERROR(path);
            if (!path->value) {
                return diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
                    forms_.token_span(entries.front()), "constructors path");
            }

            exports.constructor_paths.push_back(*path);
            entries = entries.subspan(1);
        }

        auto const start{exports.types.size()};
        for (auto entry : entries) {
            RETURN_IF_ERROR(bind_s7_type(context, entry));
        }

        if (constructors) {
            exports.constructor_ranges.push_back(declaration_range(start, exports.types.size()));
        }
    }
    return {};
}

}
