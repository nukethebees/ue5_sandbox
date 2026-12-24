#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/macro_evaluator.h>
#include <lispb/macro_expansions.h>
#include <lispb/module_lookups.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <vector>

namespace lispb {

auto MacroEvaluator::validate_macro(FormId form, std::span<FormId const> children) const
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto const parameter_list{children[2]};
    if (parameter_list.kind() != FormKind::List) {
        return diagnostics_.add<DiagnosticKind::ExpectedDefmacroNameParametersExpression>(
            forms_.token_span(tokens_, form));
    }

    auto const keyword{tokens_.keyword(forms_.token(children[1]))};
    if (keyword && is_reserved_macro_name(*keyword)) {
        return diagnostics_.add<DiagnosticKind::InvalidMacroName>(forms_.token_span(tokens_, form));
    }

    auto const parameters{forms_.children(parameter_list)};
    auto const count{parameters.size()};
    auto const parameter_name{
        [this](FormId parameter) { return tokens_.text_id(forms_.token(parameter)); }};

    for (std::size_t i{}; i < count; ++i) {
        auto const preceding{parameters.first(i)};
        auto token{forms_.token(parameters[i])};
        auto word{tokens_.keyword(token)};
        if (word == LanguageKeyword::Rest) {
            if (i + 2 != count) {
                return diagnostics_.add<DiagnosticKind::RestRequiresOneFinalParameter>(
                    forms_.token_span(tokens_, form));
            }

            ++i;
            token = forms_.token(parameters[i]);
            word = tokens_.keyword(token);
        }

        auto const parameter{parameters[i]};
        if (parameter.kind() != FormKind::Symbol || word == LanguageKeyword::Rest ||
            std::ranges::contains(preceding, tokens_.text_id(token), parameter_name)) {
            return diagnostics_.add<DiagnosticKind::InvalidOrDuplicateMacroParameter>(
                forms_.token_span(tokens_, parameter));
        }

        RETURN_IF_ERROR(
            forms_.identifier(diagnostics_, sources_, tokens_, parameter, "macro parameter"));
    }

    return {};
}

auto MacroEvaluator::bind_macros(std::span<FormSpan const> root_form_spans,
                                 ModuleLookups& module_lookups) -> DiagnosticId {
    using Result = DiagnosticId;

    std::size_t total{};
    for (auto root_form_span : root_form_spans) {
        for (auto form : forms_.ids(root_form_span)) {
            if (forms_.head_keyword(tokens_, form) == LanguageKeyword::Macro) {
                ++total;
            }
        }
    }

    module_lookups.reserve_macros(total);
    for (auto root_form_span : root_form_spans) {
        module_lookups.begin_module_macros();
        for (auto form : forms_.ids(root_form_span)) {
            if (forms_.head_keyword(tokens_, form) != LanguageKeyword::Macro) {
                continue;
            }

            auto const children{forms_.children(form)};
            if (children.size() != 4 || children[1].kind() != FormKind::Symbol) {
                return diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
                    forms_.token_span(tokens_, form));
            }

            auto name{forms_.identifier(diagnostics_, sources_, tokens_, children[1], "binding")};
            RETURN_IF_ERROR(name);
            RETURN_IF_ERROR(validate_macro(form, children));

            RETURN_IF_ERROR(module_lookups.bind_macro(diagnostics_, tokens_, forms_, *name, form));
        }
    }

    return {};
}

auto MacroEvaluator::expand(std::span<FormSpan> root_form_spans, ModuleLookups& module_lookups)
    -> DiagnosticId {
    using Result = DiagnosticId;

    RETURN_IF_ERROR(bind_macros(root_form_spans, module_lookups));

    std::vector<FormId> expanded_ids;
    for (auto& root_form_span : root_form_spans) {
        expanded_ids.clear();
        std::size_t steps{};
        for (std::uint32_t i{}; i < root_form_span.count; ++i) {
            auto const form{forms_.ids(root_form_span)[i]};
            RETURN_IF_ERROR(expand_form(module_lookups, form, 0, true, {}, expanded_ids, steps));
        }

        root_form_span = forms_.append_ids(expanded_ids);
    }

    return {};
}

auto MacroEvaluator::traced_syntax(FormId form, ExpansionId trace) -> FormId {
    if (trace == ExpansionId{}) {
        return form;
    }

    if (is_leaf(form.kind())) {
        return forms_.add_leaf(forms_.token(form), form.kind(), trace);
    }

    auto const count{forms_.children(form).size()};
    std::vector<FormId> children;
    children.reserve(count);

    for (std::size_t i{}; i < count; ++i) {
        children.push_back(traced_syntax(forms_.children(form)[i], trace));
    }

    auto closing{forms_.closing_span(tokens_, form)};
    closing.expansion = trace;

    return forms_.add_list(tokens_, forms_.token(form), children, closing);
}

auto MacroEvaluator::evaluate_macro(FormId form,
                                    StringId name,
                                    FormId declaration,
                                    ExpansionId& expansion) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    auto const arguments{forms_.children(form).subspan(1)};
    auto const definition{forms_.children(declaration)};
    auto const body{definition[3]};
    auto const parameters{forms_.children(definition[2])};
    auto const size{parameters.size()};
    auto const variadic{size >= 2 && tokens_.keyword(forms_.token(parameters[size - 2])) ==
                                         LanguageKeyword::Rest};
    auto const parameter_count{variadic ? size - 2 : size};
    if (arguments.size() < parameter_count || (!variadic && arguments.size() != parameter_count)) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MacroExpectsArguments>(
            forms_.token_span(tokens_, form), sources_.strings().view(name), parameter_count));
    }

    std::vector<Binding> bindings;
    bindings.reserve(parameter_count + 1);

    for (std::uint32_t i{}; i < parameter_count; ++i) {
        auto const parameter{tokens_.text_id(forms_.token(parameters[i]))};
        bindings.push_back({parameter, arguments[i]});
    }

    if (variadic) {
        auto const rest{tokens_.text_id(forms_.token(parameters.back()))};
        auto const tail{arguments.subspan(parameter_count)};
        std::vector<FormId> rest_arguments{tail.begin(), tail.end()};
        auto list{forms_.add_list(
            tokens_, forms_.token(form), rest_arguments, forms_.closing_span(tokens_, form))};
        bindings.push_back({rest, list});
    }

    auto invocation{forms_.token_span(tokens_, form)};
    if (expansion != ExpansionId{}) {
        invocation.expansion = expansion;
    }

    expansion = expansions_.add(name, invocation, forms_.token_span(tokens_, body));

    switch (body.kind()) {
        case FormKind::Integer:
        case FormKind::Float32:
        case FormKind::Float64:
        case FormKind::Boolean:
        case FormKind::String:
            return err<Result>(diagnostics_.add<DiagnosticKind::MacroMustReturnSyntax>(
                forms_.token_span(tokens_, body)));
        default:
            return evaluate(body, bindings);
    }
}

auto MacroEvaluator::evaluate(FormId form, std::vector<Binding>& bindings) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    switch (form.kind()) {
        case FormKind::Symbol: {
            auto const token{forms_.token(form)};
            auto const name{tokens_.text_id(token)};
            for (auto const& binding : bindings | std::views::reverse) {
                if (binding.name == name) {
                    return ok<Result>(binding.form);
                }
            }

            return err<Result>(diagnostics_.add<DiagnosticKind::UnboundSymbol>(
                forms_.span(tokens_, form), tokens_.text(sources_.strings(), token)));
        }

        case FormKind::String:
            return ok<Result>(form);
        case FormKind::Integer:
        case FormKind::Float32:
        case FormKind::Float64:
        case FormKind::Boolean: {
            auto const token{forms_.token(form)};
            auto const literal{tokens_.add(sources_.strings(),
                                           tokens_.kind(token),
                                           {},
                                           forms_.span(tokens_, form),
                                           {},
                                           tokens_.payload(token))};
            return ok<Result>(forms_.add_leaf(literal, form.kind()));
        }
        case FormKind::RawLiteral:
            return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedANumericLiteral>(
                forms_.span(tokens_, form)));
        case FormKind::List:
            break;
    }

    auto const children{forms_.children(form)};
    auto const operation{!children.empty() && children.front().kind() == FormKind::Symbol
                             ? tokens_.keyword(forms_.token(children.front()))
                             : std::nullopt};
    if (!operation) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(forms_.span(tokens_, form)));
    }

    switch (*operation) {
        case LanguageKeyword::Splice:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::SpliceRequiresASiblingExpansionContext>(
                    forms_.span(tokens_, form)));
        case LanguageKeyword::ForList:
            return collect(form, children, bindings);
        case LanguageKeyword::Quote:
        case LanguageKeyword::Quasiquote: {
            if (children.size() != 2) {
                return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                    forms_.span(tokens_, form)));
            }

            auto const operand{children[1]};
            if (operation == LanguageKeyword::Quote || is_leaf(operand.kind())) {
                return ok<Result>(operand);
            }

            auto const parts{forms_.children(operand)};
            auto const head{!parts.empty() && parts.front().kind() == FormKind::Symbol
                                ? tokens_.keyword(forms_.token(parts.front()))
                                : std::nullopt};
            if (head != LanguageKeyword::Unquote && head != LanguageKeyword::UnquoteSplicing) {
                return quasiquote(operand, parts.size(), bindings);
            }

            if (parts.size() != 2) {
                return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                    forms_.span(tokens_, operand)));
            }

            if (head == LanguageKeyword::UnquoteSplicing) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresAQuasiquotedList>(
                        forms_.span(tokens_, operand)));
            }

            return evaluate(parts[1], bindings);
        }
        case LanguageKeyword::Unquote:
            return err<Result>(diagnostics_.add<DiagnosticKind::UnquoteOutsideQuasiquote>(
                forms_.span(tokens_, form)));
        case LanguageKeyword::UnquoteSplicing:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresAQuasiquotedList>(
                    forms_.span(tokens_, form)));
        default:
            return err<Result>(diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(
                forms_.span(tokens_, form)));
    }
}

auto MacroEvaluator::collect(FormId form,
                             std::span<FormId const> children,
                             std::vector<Binding>& bindings) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    if (children.size() != 3) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedForListPatternSequenceBody>(
            forms_.span(tokens_, form)));
    }

    auto const clause{children[1]};
    auto const parts{clause.kind() == FormKind::List ? forms_.children(clause)
                                                     : std::span<FormId const>{}};
    if (parts.size() != 2) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedPatternSequenceInForList>(
            forms_.span(tokens_, clause)));
    }

    auto const pattern{parts[0]};
    auto const sequence{parts[1]};
    auto const body{children[2]};
    auto const destructure{pattern.kind() == FormKind::List};
    auto const fields{destructure ? forms_.children(pattern) : std::span{&pattern, 1}};
    std::vector<StringId> names;
    for (auto field : fields) {
        if (field.kind() != FormKind::Symbol ||
            std::ranges::contains(names, tokens_.text_id(forms_.token(field)))) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::ExpectedADistinctBindingNameInForList>(
                    forms_.span(tokens_, field)));
        }

        auto const name{
            forms_.identifier(diagnostics_, sources_, tokens_, field, "for/list binding")};
        RETURN_IF_ERROR(name);
        names.push_back(*name);
    }

    auto const rows{evaluate(sequence, bindings)};
    RETURN_IF_ERROR(rows);
    if (rows->kind() != FormKind::List) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ForListRequiresListSyntax>(
            forms_.span(tokens_, sequence)));
    }

    auto const count{forms_.children(*rows).size()};
    auto const outer_size{bindings.size()};
    auto const width{names.size()};
    std::vector<FormId> results;
    results.reserve(count);

    for (std::size_t i{}; i < count; ++i) {
        auto const row{forms_.children(*rows)[i]};
        if (destructure) {
            auto const list{row.kind() == FormKind::List};
            auto const values{list ? forms_.children(row) : std::span<FormId const>{}};
            if (!list || values.size() != width) {
                return err<Result>(diagnostics_.add<DiagnosticKind::ForListExpectsARowWithFields>(
                    forms_.span(tokens_, row), width));
            }

            for (std::size_t j{}; j < width; ++j) {
                bindings.push_back({names[j], values[j]});
            }
        } else {
            bindings.push_back({names.front(), row});
        }

        auto const result{evaluate(body, bindings)};
        bindings.resize(outer_size);
        RETURN_IF_ERROR(result);
        results.push_back(*result);
    }

    return ok<Result>(
        forms_.add_list(tokens_, forms_.token(form), results, forms_.closing_span(tokens_, form)));
}

auto MacroEvaluator::quasiquote(FormId form, std::size_t count, std::vector<Binding>& bindings)
    -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    std::vector<FormId> children;
    bool changed{};
    for (std::size_t i{}; i < count; ++i) {
        auto const child{forms_.children(form)[i]};
        if (is_leaf(child.kind())) {
            if (changed) {
                children.push_back(child);
            }
            continue;
        }

        auto const parts{forms_.children(child)};
        auto const head{!parts.empty() && parts.front().kind() == FormKind::Symbol
                            ? tokens_.keyword(forms_.token(parts.front()))
                            : std::nullopt};
        auto const splice{head == LanguageKeyword::UnquoteSplicing};
        FormId expanded;
        if (splice || head == LanguageKeyword::Unquote) {
            if (parts.size() != 2) {
                if (splice) {
                    return err<Result>(
                        diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresOneOperand>(
                            forms_.span(tokens_, child)));
                }

                return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                    forms_.span(tokens_, child)));
            }

            ASSIGN_OR_RETURN(expanded, evaluate(parts[1], bindings));
            if (splice && expanded.kind() != FormKind::List) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresListSyntax>(
                        forms_.span(tokens_, child)));
            }
        } else {
            ASSIGN_OR_RETURN(expanded, quasiquote(child, parts.size(), bindings));
        }

        if (!changed && (splice || child != expanded)) {
            children.reserve(count);
            children.append_range(forms_.children(form).first(i));
            changed = true;
        }

        if (splice) {
            children.append_range(forms_.children(expanded));
        } else if (changed) {
            children.push_back(expanded);
        }
    }

    return ok<Result>(
        changed ? forms_.add_list(
                      tokens_, forms_.token(form), children, forms_.closing_span(tokens_, form))
                : form);
}

auto MacroEvaluator::expand_form(ModuleLookups const& module_lookups,
                                 FormId form,
                                 unsigned depth,
                                 bool authored_root,
                                 ExpansionId trace,
                                 std::vector<FormId>& output,
                                 std::size_t& steps) -> DiagnosticId {
    auto const failure{
        expand_into(module_lookups, form, depth, authored_root, trace, output, steps)};
    if (failure != DiagnosticId{} && trace != ExpansionId{} &&
        diagnostics_.span(failure).expansion == ExpansionId{}) {
        diagnostics_.set_expansion(failure, trace);
    }

    return failure;
}

auto MacroEvaluator::expand_into(ModuleLookups const& module_lookups,
                                 FormId form,
                                 unsigned depth,
                                 bool authored_root,
                                 ExpansionId& trace,
                                 std::vector<FormId>& output,
                                 std::size_t& steps) -> DiagnosticId {
    using Result = DiagnosticId;

    while (true) {
        if ((trace != ExpansionId{} && ++steps > 100000) || depth > 128) {
            return diagnostics_
                .add<DiagnosticKind::RecursiveMacroExpansionOrExpansionLimitExceeded>(
                    forms_.token_span(tokens_, form));
        }

        if (is_leaf(form.kind())) {
            output.push_back(traced_syntax(form, trace));
            return {};
        }

        auto const children{forms_.children(form)};
        auto const count{children.size()};
        if (children.empty() || children.front().kind() != FormKind::Symbol) {
            return expand_list(module_lookups, form, count, false, depth, trace, output, steps);
        }

        auto const head_token{forms_.token(children.front())};
        auto const head{tokens_.keyword(head_token)};
        if (head == LanguageKeyword::Quote || head == LanguageKeyword::Quasiquote ||
            head == LanguageKeyword::ForList) {
            output.push_back(traced_syntax(form, trace));
            return {};
        }

        if (head == LanguageKeyword::Unquote || head == LanguageKeyword::UnquoteSplicing) {
            return diagnostics_.add<DiagnosticKind::UnquoteOutsideQuasiquote>(
                forms_.token_span(tokens_, form));
        }

        if (authored_root && head == LanguageKeyword::Macro) {
            return {};
        }

        if (authored_root && head == LanguageKeyword::Definition) {
            return expand_list(module_lookups, form, count, true, depth, trace, output, steps);
        }

        if ((head && is_module_form(*head)) || head == LanguageKeyword::Include) {
            return diagnostics_.add<DiagnosticKind::UnexpectedBindingForm>(
                forms_.token_span(tokens_, form));
        }

        if (head == LanguageKeyword::Splice) {
            for (std::size_t i{1}; i < count; ++i) {
                auto const child{forms_.children(form)[i]};
                RETURN_IF_ERROR(
                    expand_form(module_lookups, child, depth, false, trace, output, steps));
            }

            return {};
        }

        auto const name{tokens_.text_id(head_token)};
        ModuleId const module{tokens_.span(head_token).file};
        auto const row{module_lookups.lookup_macro(tokens_, module, name)};
        if (!row) {
            return expand_list(module_lookups, form, count, false, depth, trace, output, steps);
        }

        ASSIGN_OR_RETURN(form,
                         evaluate_macro(form, name, module_lookups.macro_forms()[*row], trace));
        authored_root = false;
        ++depth;
    }
}

auto MacroEvaluator::expand_list(ModuleLookups const& module_lookups,
                                 FormId form,
                                 std::size_t count,
                                 bool binding,
                                 unsigned depth,
                                 ExpansionId trace,
                                 std::vector<FormId>& output,
                                 std::size_t& steps) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const start{output.size()};

    for (std::size_t i{}; i < count; ++i) {
        auto const child{forms_.children(form)[i]};
        if (binding && i < 2) {
            output.push_back(child);
            continue;
        }

        RETURN_IF_ERROR(expand_form(module_lookups, child, depth, false, trace, output, steps));
    }

    auto const children{std::span{output}.subspan(start)};
    if (binding && children.size() != count) {
        return diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
            forms_.token_span(tokens_, form));
    }

    auto result{form};
    auto const original{forms_.children(form)};
    if (trace != ExpansionId{} || !std::ranges::equal(children, original)) {
        if (!children.empty() && original.front().kind() == FormKind::List &&
            children.front().kind() == FormKind::Symbol) {
            auto const head{tokens_.keyword(forms_.token(children.front()))};
            if (head && (is_module_form(*head) || *head == LanguageKeyword::Include)) {
                return diagnostics_.add<DiagnosticKind::UnexpectedBindingForm>(
                    forms_.token_span(tokens_, children.front()));
            }
        }

        auto closing{forms_.closing_span(tokens_, form)};
        if (trace != ExpansionId{}) {
            closing.expansion = trace;
        }

        result = forms_.add_list(tokens_, forms_.token(form), children, closing);
    }

    output.resize(start);
    output.push_back(result);

    return {};
}
}
