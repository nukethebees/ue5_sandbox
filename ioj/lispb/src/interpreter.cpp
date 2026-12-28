#include "interpreter.h"

#include "cpp_requests.h"
#include "property.h"
#include "s7_exports.h"
#include "semantic_columns.h"
#include <ioj/enum_traits.h>
#include <ioj/min_max.h>

#include <lispb/builtin_function.h>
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
#include <lispb/resolved_symbol.h>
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
}

auto Interpreter::run(std::span<FormSpan const> root_form_spans) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const module_count{root_form_spans.size()};

    graph.register_type(TypeKind::Boolean, "bool");
    graph.register_type(TypeKind::Macro, "macro");
    graph.register_type(TypeKind::ExportCpp, "export-cpp");
    graph.register_type(TypeKind::ExportS7, "export-s7");

    // Visit even unreferenced declarations before binding exports.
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

    // Bind exports in module order.
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        ModuleId const module{module_index};

        // Process S7 and C++ exports in source order.
        for (auto form : forms_.ids(root_form_spans[module_index])) {
            auto const word{forms_.head_keyword(form)};
            assert(word);
            switch (*word) {
                case LanguageKeyword::ExportS7: {
                    EvalContext context;
                    RETURN_IF_ERROR(analyze_s7(context, module, form));
                    break;
                }
                case LanguageKeyword::ExportCpp: {
                    EvalContext context;

                    // Analyze C++ maps, headers and posts.
                    for (auto child : forms_.children(form).subspan(1)) {
                        auto const head{forms_.head_keyword(child)};
                        if (!head) {
                            return unexpected_child(diagnostics_, tokens_, forms_, child);
                        }

                        switch (*head) {
                            case LanguageKeyword::Map:
                                RETURN_IF_ERROR(analyze_map(context, module, child));
                                break;
                            case LanguageKeyword::Header:
                                RETURN_IF_ERROR(analyze_header(context, module, child));
                                break;
                            case LanguageKeyword::Post:
                                RETURN_IF_ERROR(analyze_post(context, module, child));
                                break;
                            default:
                                return unexpected_child(diagnostics_, tokens_, forms_, child);
                        }
                    }

                    break;
                }
                default:
                    break;
            }
        }
    }

    assigned_.clear();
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
            return err<Result>(
                diagnostics_.add<DiagnosticKind::ExpectedANumericLiteral>(forms_.span(form)));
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

    return apply_arithmetic(context, form, context.exprs.builtin_function(head), arguments);
}

auto Interpreter::apply_arithmetic(EvalContext& context,
                                   FormId form,
                                   BuiltinFunction op,
                                   std::span<ExprId const> operands) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;

    auto& exprs{context.exprs};
    auto const name{builtin_names_[op]};
    auto incompatible = [&](ExprId rhs) -> FailureId {
        auto const span{forms_.span(exprs.origin(rhs))};

        switch (rhs.kind()) {
            case ExprKind::IntegerLiteral:
                return diagnostics_.add<DiagnosticKind::IncompatibleIntegerOperand>(
                    span, name, exprs.integer(rhs));
            case ExprKind::Float32Literal:
                return diagnostics_.add<DiagnosticKind::IncompatibleFloat32Operand>(
                    span, name, exprs.float32(rhs));
            case ExprKind::Float64Literal:
                return diagnostics_.add<DiagnosticKind::IncompatibleFloat64Operand>(
                    span, name, exprs.float64(rhs));
            default:
                return diagnostics_.add<DiagnosticKind::IncompatibleOperand>(
                    span, name, spelling(context, rhs));
        }
    };

    if ((op == BuiltinFunction::Subtract && operands.empty()) ||
        (op == BuiltinFunction::Divide && operands.size() < 2)) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectsAtLeastOperandsGot>(
            forms_.span(form), name, op == BuiltinFunction::Divide ? 2u : 1u, operands.size()));
    }

    if (operands.empty()) {
        return ok<Result>(
            exprs.add_integer(form, SignedMagnitude{op == BuiltinFunction::Multiply ? 1 : 0}));
    }

    auto const first{operands.front()};
    auto const type{first.kind()};
    if (exprs.is_float(first)) {
        auto fold = [&](auto result) -> ErrorOr<decltype(result)> {
            using Result = ErrorOr<decltype(result)>;

            using Float = decltype(result);
            if (op == BuiltinFunction::Subtract && operands.size() == 1) {
                result = -result;
            }

            for (auto const rhs : operands.subspan(1)) {
                if (rhs.kind() != type) {
                    return err<Result>(incompatible(rhs));
                }

                auto const value{static_cast<Float>(exprs.float_as_double(rhs))};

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
                            if constexpr (std::same_as<Float, float>) {
                                return err<Result>(
                                    diagnostics_.add<DiagnosticKind::Float32DivisionByZero>(
                                        forms_.span(form), result, value));
                            } else {
                                return err<Result>(
                                    diagnostics_.add<DiagnosticKind::Float64DivisionByZero>(
                                        forms_.span(form), result, value));
                            }
                        }

                        result /= value;
                        break;
                }

                if (!std::isfinite(result)) {
                    return err<Result>(diagnostics_.add<DiagnosticKind::FloatingResultOutOfRange>(
                        forms_.span(form)));
                }
            }

            return ok<Result>(result);
        };

        if (type == ExprKind::Float32Literal) {
            auto fold_result{fold(exprs.float32(first))};
            RETURN_IF_ERROR(fold_result);

            return ok<Result>(exprs.add_float32(form, *fold_result));
        }

        auto fold_result2{fold(exprs.float64(first))};
        RETURN_IF_ERROR(fold_result2);

        return ok<Result>(exprs.add_float64(form, *fold_result2));
    }

    if (type != ExprKind::IntegerLiteral) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedNumberGot>(
            forms_.span(exprs.origin(first)), spelling(context, first)));
    }

    auto n{exprs.integer(first)};
    if (op == BuiltinFunction::Subtract && operands.size() == 1) {
        n = SignedMagnitude::from_parts(!n.negative, n.magnitude);
    }

    for (auto const rhs : operands.subspan(1)) {
        if (rhs.kind() != type) {
            return err<Result>(incompatible(rhs));
        }

        auto v = exprs.integer(rhs);
        auto a = n.magnitude;
        auto b = v.magnitude;
        constexpr auto max = std::numeric_limits<std::uint64_t>::max();

        if (op == BuiltinFunction::Multiply || op == BuiltinFunction::Divide) {
            if (op == BuiltinFunction::Divide && b == 0) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::IntegerDivisionByZero>(forms_.span(form), n));
            }

            if (op == BuiltinFunction::Multiply && b && a > max / b) {
                return err<Result>(diagnostics_.add<DiagnosticKind::IntegerMultiplicationOverflow>(
                    forms_.span(form), a, b));
            }

            n = SignedMagnitude::from_parts(n.negative != v.negative,
                                            op == BuiltinFunction::Multiply ? a * b : a / b);
        } else {
            auto sign = v.negative != (op == BuiltinFunction::Subtract);
            if (n.negative == sign) {
                if (a > max - b) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::IntegerAdditionOrSubtractionOverflow>(
                            forms_.span(form), name, a, b));
                }

                n = SignedMagnitude::from_parts(sign, a + b);
            } else {
                n = SignedMagnitude::from_parts(a > b ? n.negative : sign, a > b ? a - b : b - a);
            }
        }
    }

    return ok<Result>(exprs.add_integer(form, n));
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
        if (module_lookups_.keyword(*id) == LanguageKeyword::Definition) {
            return eval_symbol(context, *id);
        }
    } else {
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

    if (args.front().kind() != FormKind::List) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustBeAList>(
            forms_.token_span(args.front()), "let bindings"));
    }

    LexicalFrameGuard const guard{context, current_frame(context)};
    auto const offset{context.frames.back().bindings.offset};
    auto const bindings{forms_.children(args.front())};
    for (auto binding : bindings) {
        if (binding.kind() != FormKind::List || forms_.children(binding).size() != 2) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
                forms_.token_span(binding)));
        }

        auto const pair{forms_.children(binding)};
        if (pair.front().kind() != FormKind::Symbol) {
            return err<Result>(diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
                forms_.token_span(pair.front())));
        }

        auto const name{tokens_.text_id(forms_.token(pair.front()))};
        if (std::ranges::contains(std::span{context.binding_names}.subspan(offset), name)) {
            return err<Result>(diagnostics_.add<DiagnosticKind::DuplicateBinding>(
                forms_.token_span(pair.front()), name));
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

auto Interpreter::resolve_symbol(EvalContext& context, ModuleSymbolId id)
    -> ErrorOr<ResolvedSymbol> {
    using Result = ErrorOr<ResolvedSymbol>;

    if (auto const symbol{module_lookups_.try_resolved(id)}) {
        return ok<Result>(*symbol);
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

    auto const symbol{build_symbol(context, id)};
    RETURN_IF_ERROR(symbol);

    module_lookups_.resolve(id, *symbol);
    return symbol;
}

auto Interpreter::build_symbol(EvalContext& context, ModuleSymbolId id) -> ErrorOr<ResolvedSymbol> {
    using Result = ErrorOr<ResolvedSymbol>;

    if (context.depth == EvalContext::max_depth) {
        return err<Result>(diagnostics_.add<DiagnosticKind::EvaluationDepthLimitExceeded>(
            forms_.span(module_lookups_.form(id)), EvalContext::max_depth));
    }

    EvaluationDepthGuard const depth_guard{context.depth};
    ActiveSymbolGuard const active_guard{context.active, id};
    LexicalFrameGuard const frame_guard{context, {}};

    if (module_lookups_.keyword(id) == P::Definition) {
        auto const expression{forms_.children(module_lookups_.form(id))[2]};
        auto const value{eval(context, expression)};
        RETURN_IF_ERROR(value);

        return ok<Result>(ResolvedSymbol::make_constant(constants_.add(context.exprs, *value)));
    }

    auto const type{analyze_type(context, id)};
    RETURN_IF_ERROR(type);
    return ok<Result>(ResolvedSymbol::make_type(*type));
}

auto Interpreter::eval_symbol(EvalContext& context, ModuleSymbolId id) -> ErrorOr<ExprId> {
    using Result = ErrorOr<ExprId>;

    auto const symbol{resolve_symbol(context, id)};
    RETURN_IF_ERROR(symbol);

    switch (symbol->kind()) {
        case ResolvedSymbolKind::Constant:
            return ok<Result>(constants_.materialize(symbol->constant(), context.exprs));
        case ResolvedSymbolKind::Type:
            return ok<Result>(context.exprs.add_type(module_lookups_.form(id), symbol->type()));
    }

    std::unreachable();
}

auto Interpreter::integer(EvalContext& context, FormId form, std::string_view purpose)
    -> ErrorOr<SignedMagnitude> {
    using Result = ErrorOr<SignedMagnitude>;

    ExprId id;
    ASSIGN_OR_RETURN(id, eval(context, form));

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
        case ExprKind::ExportCpp:
        case ExprKind::ExportS7:
            std::unreachable();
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

    auto n_result{integer(context, form, purpose)};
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

auto Interpreter::named_type(EvalContext& context, ModuleId module, FormId form, TypeUse use)
    -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;

    if (use == TypeUse::operand) {
        auto const token{forms_.token(form)};
        if (form.kind() != FormKind::Symbol) {
            return err<Result>(diagnostics_.add<DiagnosticKind::UnknownLogicalTypeReference>(
                forms_.token_span(form), tokens_.text_id(token)));
        }

        if (tokens_.keyword(token) == P::Bool) {
            return ok<Result>(TypeId::make_boolean());
        }
    }

    auto const purpose{use == TypeUse::operand ? "type reference" : "exported type"};
    auto name{forms_.identifier(diagnostics_, form, purpose)};
    RETURN_IF_ERROR(name);

    auto const id{module_lookups_.try_lookup(tokens_, module, *name)};
    if (!id || !is_type_declaration(module_lookups_.keyword(*id))) {
        return err<Result>(diagnostics_.add<DiagnosticKind::UnknownLogicalTypeReference>(
            forms_.token_span(form), *name));
    }

    auto const expression{eval_symbol(context, *id)};
    RETURN_IF_ERROR(expression);
    return ok<Result>(context.exprs.type_value(*expression));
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

auto Interpreter::analyze_initializer(EvalContext& context, FormId form) -> ErrorOr<Initializer> {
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

    auto& values{graph.records_.initializer_values};
    switch (id.kind()) {
        case ExprKind::IntegerLiteral:
            return ok<Result>(
                add(InitializerKind::integer, values.integers, context.exprs.integer(id)));
        case ExprKind::Float32Literal:
            return ok<Result>(
                add(InitializerKind::float32, values.float32_values, context.exprs.float32(id)));
        case ExprKind::Float64Literal:
            return ok<Result>(
                add(InitializerKind::float64, values.float64_values, context.exprs.float64(id)));
        case ExprKind::BooleanLiteral:
            return ok<Result>(Initializer{InitializerKind::boolean,
                                          static_cast<std::uint32_t>(context.exprs.boolean(id))});
        case ExprKind::Syntax:
            if (auto const quoted{context.exprs.quoted(id)};
                quoted.kind() == FormKind::Symbol &&
                tokens_.keyword(forms_.token(quoted)) == P::Default) {
                return ok<Result>(Initializer{InitializerKind::type_default});
            }

            break;
        case ExprKind::Macro:
        case ExprKind::ExportCpp:
        case ExprKind::ExportS7:
        case ExprKind::StringLiteral:
        case ExprKind::Type:
        case ExprKind::BuiltinFunction:
        case ExprKind::Unknown:
            break;
    }

    return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedAScalarInitializerOrCppExpression>(
        forms_.token_span(form)));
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
        auto type{named_type(context, symbol.owner, (*args)[1])};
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
            ASSIGN_OR_RETURN(payload, named_type(context, symbol.owner, first));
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

        ASSIGN_OR_RETURN(type, named_type(context, symbol.owner, forms_.children(child)[1]));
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
                                        ModuleId module,
                                        FormId form,
                                        bool packed,
                                        std::optional<TypeId>& accessor_enum,
                                        std::vector<RecordMember>& members) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Member, 2)};
    RETURN_IF_ERROR(args);
    auto name{forms_.identifier(diagnostics_, (*args)[0], "record member name")};
    RETURN_IF_ERROR(name);
    auto type{named_type(context, module, (*args)[1])};
    RETURN_IF_ERROR(type);

    RecordMember member{*name, *type};
    for (auto child : args->subspan(2)) {
        auto const key{property_keyword(tokens_, forms_, child)};
        if (!packed && key == P::Default) {
            if (member.initializer.kind != InitializerKind::absent) {
                return duplicate_property(diagnostics_, tokens_, forms_, child);
            }

            ASSIGN_OR_RETURN(member.initializer,
                             analyze_initializer(context, forms_.children(child)[1]));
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

        if (parts[0].kind() != FormKind::Symbol) {
            return diagnostics_.add<DiagnosticKind::ExpectedALispbEnumReference>(
                forms_.token_span(parts[0]));
        }

        auto accessor{named_type(context, module, parts[0])};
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
            RETURN_IF_ERROR(analyze_record_member(
                context, symbol.owner, child, packed, accessor_enum, members));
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

auto Interpreter::resolve_initializer(TypeId record, std::uint32_t member) -> DiagnosticId {
    auto& records{graph.records_};
    auto& value{records.member_initializer[member]};
    auto const kind{value.kind};
    if (kind == InitializerKind::absent || kind == InitializerKind::target) {
        return {};
    }

    auto const context{[&] {
        return std::format("Record '{}' member '{}'",
                           strings_.view(graph.name(record)),
                           strings_.view(records.member_name[member]));
    }};
    auto const type{records.member_type[member]};
    auto& payloads{records.initializer_values};
    auto const propagate{kind == InitializerKind::type_default};

    switch (type.kind()) {
        case TypeKind::Boolean:
            if (propagate) {
                value = {InitializerKind::boolean, 0};
            } else if (kind != InitializerKind::boolean) {
                return diagnostics_.add<DiagnosticKind::RequiresABooleanInitializer>({}, context());
            }
            return {};
        case TypeKind::IntegerScalar: {
            auto const row{type.integer_scalar().value()};
            auto const& domain{graph.integer_scalars_};
            auto const minimum{domain.minimum_value[row]};
            auto const maximum{domain.maximum_value[row]};
            if (propagate) {
                value = {InitializerKind::integer,
                         static_cast<std::uint32_t>(payloads.integers.size())};
                payloads.integers.push_back(std::clamp(SignedMagnitude{}, minimum, maximum));
                return {};
            }

            if (kind != InitializerKind::integer) {
                return diagnostics_.add<DiagnosticKind::RequiresAnIntegerInitializer>({},
                                                                                      context());
            }

            auto const number{payloads.integers[value.index]};
            if ((number < minimum || number > maximum) &&
                !std::ranges::contains(domain.named_codes[row], number, &NamedCode::value)) {
                return diagnostics_.add<DiagnosticKind::IntegerInitializerIsOutOfRange>({},
                                                                                        context());
            }
            return {};
        }
        case TypeKind::FloatingPointScalar: {
            auto const normalize = [&]<typename Float>(InitializerKind destination,
                                                       std::vector<Float>& column) -> DiagnosticId {
                if (kind == destination) {
                    return {};
                }

                Float result{};
                switch (kind) {
                    case InitializerKind::type_default:
                        break;
                    case InitializerKind::integer: {
                        auto const number{payloads.integers[value.index]};
                        result = static_cast<Float>(number.magnitude);
                        if (number.negative) {
                            result = -result;
                        }
                        break;
                    }
                    case InitializerKind::float32:
                        result = payloads.float32_values[value.index];
                        break;
                    case InitializerKind::float64: {
                        auto const number{payloads.float64_values[value.index]};
                        if (std::abs(number) > std::numeric_limits<Float>::max()) {
                            return diagnostics_.add<DiagnosticKind::InitializerExceedsFloatRange>(
                                {}, context());
                        }
                        result = static_cast<Float>(number);
                        break;
                    }
                    default:
                        return diagnostics_.add<DiagnosticKind::RequiresANumericInitializer>(
                            {}, context());
                }

                value = {destination, static_cast<std::uint32_t>(column.size())};
                column.push_back(result);
                return {};
            };

            if (graph.floating_point_format(type) == FloatingPointFormat::Ieee754Binary32) {
                return normalize(InitializerKind::float32, payloads.float32_values);
            }
            return normalize(InitializerKind::float64, payloads.float64_values);
        }
        case TypeKind::Record: {
            auto const row{type.record().value()};
            if (propagate && !records.packed[row] && records.constructor_members[row].empty()) {
                return {};
            }
            break;
        }
        default:
            break;
    }

    if (propagate) {
        return diagnostics_.add<DiagnosticKind::UnsupportedTypeDefault>({}, context());
    }
    return diagnostics_.add<DiagnosticKind::IncompatibleScalarInitializer>({}, context());
}

auto Interpreter::resolve_record(TypeId record) -> DiagnosticId {
    using Result = DiagnosticId;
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

        RETURN_IF_ERROR(resolve_initializer(record, member));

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
    auto const row{metadata_row(type)};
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
// C++ exports
/* **************************************** */
auto Interpreter::cpp_lines(FormId value, LanguageKeyword key) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    if (value.kind() != FormKind::RawLiteral) {
        return string_list(value, key);
    }

    auto const token{forms_.token(value)};
    if (tokens_.keyword(token) != P::Cpp) {
        return err<Result>(diagnostics_.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms_.token_span(value), key, tokens_.tag(strings_, token)));
    }

    auto const text{tokens_.text_id(token)};
    if (text == StringId{}) {
        return ok<Result>(std::vector<StringId>{});
    }

    return ok<Result>(std::vector<StringId>{text});
}

auto Interpreter::analyze_namespace(FormId form, StringId header_path) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    auto name{forms_.text_id(diagnostics_, form, "namespace")};
    RETURN_IF_ERROR(name);
    if (!name->value) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MustNotBeEmpty>(
            forms_.token_span(form),
            std::format("Module '{}' namespace", strings_.view(header_path))));
    }
    return name;
}

auto Interpreter::claim_cpp_export(EvalContext& context, ModuleId module, FormId form)
    -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;
    auto type{named_type(context, module, form, TypeUse::export_target)};
    RETURN_IF_ERROR(type);
    if (!assigned_.insert(*type).second) {
        return err<Result>(diagnostics_.add<DiagnosticKind::DuplicateExport>(
            forms_.token_span(form), "C++", graph.name(*type)));
    }
    return type;
}

auto Interpreter::analyze_map(EvalContext& context, ModuleId module, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Map, 2)};
    RETURN_IF_ERROR(args);
    auto id{claim_cpp_export(context, module, (*args)[0])};
    RETURN_IF_ERROR(id);
    auto spelling{forms_.text_id(diagnostics_, (*args)[1], "C++ spelling")};
    RETURN_IF_ERROR(spelling);

    std::optional<StringId> header;
    std::size_t alignment{};
    KeywordMask seen;
    for (auto child : args->subspan(2)) {
        auto const key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        auto const value{forms_.children(child)[1]};
        switch (*key) {
            case P::Header:
                ASSIGN_OR_RETURN(header, forms_.text_id(diagnostics_, value, "header"));
                break;
            case P::Alignment: {
                auto const bytes{bounded_integer(context, value, "mapped record alignment")};
                RETURN_IF_ERROR(bytes);
                if (*bytes <= 0 || !std::has_single_bit(static_cast<unsigned>(*bytes))) {
                    return diagnostics_.add<DiagnosticKind::InvalidMappedAlignment>(
                        forms_.span(value), graph.name(*id), "expected a positive power of two");
                }

                alignment = static_cast<std::size_t>(*bytes);
                break;
            }
            default:
                return unexpected_child(diagnostics_, tokens_, forms_, child);
        }
    }

    auto const span{forms_.token_span(form)};
    if (*spelling == StringId{} || header == StringId{}) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(span, "C++", graph.name(*id));
    }

    requests.mappings.emplace(
        *id, cpp::Mapping{*spelling, header.value_or(StringId{}), span, alignment});
    return {};
}

auto Interpreter::analyze_header(EvalContext& context, ModuleId module, FormId form)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Header, 1)};
    RETURN_IF_ERROR(args);
    auto& request{requests.headers.emplace_back()};
    auto& file{request.file};
    ASSIGN_OR_RETURN(file.header, forms_.text_id(diagnostics_, args->front(), "header path"));

    auto const append = [&](FormId name) -> DiagnosticId {
        auto binding{claim_cpp_export(context, module, name)};
        RETURN_IF_ERROR(binding);
        auto const type{*binding};
        if (type.kind() == TypeKind::FloatingPointScalar) {
            return diagnostics_.add<DiagnosticKind::InvalidExport>(
                forms_.token_span(name), "C++", graph.name(type));
        }

        if (type.kind() == TypeKind::TaggedUnion) {
            request.declarations.push_back(graph.tagged_unions_.tags[type.tagged_union().value()]);
        }
        request.declarations.push_back(type);
        return {};
    };

    auto const span{forms_.token_span(form)};
    KeywordMask seen;
    for (auto child : args->subspan(1)) {
        if (is_leaf(child.kind())) {
            if (file.namespace_name.value) {
                return diagnostics_.add<DiagnosticKind::InvalidExport>(span, "C++", "namespace");
            }

            RETURN_IF_ERROR(append(child));
            continue;
        }

        if (forms_.head_keyword(child) == P::Namespace) {
            auto const body{forms_.children(child)};
            if (!request.declarations.empty() || body.size() < 3) {
                return diagnostics_.add<DiagnosticKind::InvalidExport>(span, "C++", "namespace");
            }

            ASSIGN_OR_RETURN(file.namespace_name, analyze_namespace(body[1], file.header));
            for (auto name : body.subspan(2)) {
                RETURN_IF_ERROR(append(name));
            }
            continue;
        }

        auto key{unique_property(diagnostics_, tokens_, forms_, child, seen)};
        RETURN_IF_ERROR(key);
        if (*key != P::Prelude && *key != P::Epilogue) {
            return unexpected_child(diagnostics_, tokens_, forms_, child);
        }

        auto& lines{*key == P::Prelude ? file.prelude_lines : file.epilogue_lines};
        ASSIGN_OR_RETURN(lines, cpp_lines(forms_.children(child)[1], *key));
    }

    if (request.declarations.empty() || !file.header.value) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(span, "C++", "header");
    }

    return {};
}

auto Interpreter::analyze_post(EvalContext& context, ModuleId module, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(form, P::Post, 2)};
    RETURN_IF_ERROR(args);
    if (args->size() > 2) {
        return unexpected_child(diagnostics_, tokens_, forms_, (*args)[2]);
    }

    auto target{named_type(context, module, (*args)[0], TypeUse::export_target)};
    RETURN_IF_ERROR(target);
    if (target->kind() != TypeKind::Record && target->kind() != TypeKind::IntegerScalar &&
        target->kind() != TypeKind::TaggedUnion) {
        return diagnostics_.add<DiagnosticKind::InvalidExport>(
            forms_.token_span(form), "C++", graph.name(*target));
    }

    auto const fragment{(*args)[1]};
    auto const token{forms_.token(fragment)};
    if (fragment.kind() != FormKind::RawLiteral || tokens_.keyword(token) != P::Cpp) {
        return diagnostics_.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms_.token_span(fragment), P::Post, tokens_.tag(strings_, token));
    }

    requests.post_targets.push_back(*target);
    requests.post_fragments.push_back(tokens_.text_id(token));
    return {};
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

auto Interpreter::bind_s7_type(EvalContext& context, ModuleId module, FormId form) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const list{form.kind() == FormKind::List};
    auto const children{list ? forms_.children(form) : std::span<FormId const>{}};
    if (list && children.empty()) {
        return diagnostics_.add<DiagnosticKind::NestedDeclarationMustBeginWithASymbol>(
            forms_.token_span(form));
    }

    auto type{named_type(context, module, list ? children.front() : form, TypeUse::export_target)};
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
    if (list) {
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

auto Interpreter::analyze_s7(EvalContext& context, ModuleId module, FormId form) -> DiagnosticId {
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
            RETURN_IF_ERROR(bind_s7_type(context, module, entry));
        }

        if (constructors) {
            exports.constructor_ranges.push_back(declaration_range(start, exports.types.size()));
        }
    }
    return {};
}

}
