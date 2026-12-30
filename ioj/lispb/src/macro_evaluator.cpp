#include <lispb/macro_evaluator.h>

#include <ioj/frame_array.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/macro_expansions.h>
#include <lispb/module_lookups.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>

namespace lispb {

auto MacroEvaluator::expand(std::span<FormSpan> root_form_spans,
                            ModuleLookups const& module_lookups) -> DiagnosticId {
    using Result = DiagnosticId;

    ioj::FrameArray<FormId> expanded_ids;
    for (auto& root_form_span : root_form_spans) {
        expanded_ids.clear();
        std::size_t steps{};
        for (auto const form : forms_.ids(root_form_span)) {
            RETURN_IF_ERROR(expand_form(module_lookups, form, 0, true, {}, expanded_ids, steps));
        }

        root_form_span = forms_.append_ids(expanded_ids.view());
    }

    return {};
}

auto MacroEvaluator::traced_syntax(FormId form, ExpansionId trace) -> FormId {
    if (trace == ExpansionId{}) {
        return form;
    }

    if (form.is_leaf()) {
        return forms_.add_leaf(forms_.token(form), form.kind(), trace);
    }

    auto const original{forms_.children(form)};
    ioj::FrameArray<FormId> children;
    children.reserve(static_cast<std::uint32_t>(original.size()));

    for (auto const child : original) {
        children.push_back(traced_syntax(child, trace));
    }

    auto list_span{forms_.span(form)};
    list_span.expansion = trace;

    return forms_.add_list(forms_.token(form), children.view(), list_span);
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
            forms_.token_span(form), name, parameter_count));
    }

    ioj::FrameArray<Binding> bindings;
    bindings.reserve(static_cast<std::uint32_t>(parameter_count + 1));

    for (std::uint32_t i{}; i < parameter_count; ++i) {
        auto const parameter{tokens_.text_id(forms_.token(parameters[i]))};
        bindings.push_back({parameter, arguments[i]});
    }

    if (variadic) {
        auto const rest{tokens_.text_id(forms_.token(parameters.back()))};
        auto const tail{arguments.subspan(parameter_count)};
        auto list{forms_.add_list(forms_.token(form), tail, forms_.span(form))};
        bindings.push_back({rest, list});
    }

    auto invocation{forms_.token_span(form)};
    if (expansion != ExpansionId{}) {
        invocation.expansion = expansion;
    }

    expansion = expansions_.add(name, invocation, forms_.token_span(body));

    switch (body.kind()) {
        case FormKind::Integer:
        case FormKind::Float32:
        case FormKind::Float64:
        case FormKind::Boolean:
        case FormKind::String:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::MacroMustReturnSyntax>(forms_.token_span(body)));
        default:
            return evaluate(body, bindings);
    }
}

auto MacroEvaluator::evaluate(FormId form, ioj::FrameArray<Binding>& bindings) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    switch (form.kind()) {
        case FormKind::Symbol: {
            auto const name{tokens_.text_id(forms_.token(form))};
            for (auto const& binding : bindings.view() | std::views::reverse) {
                if (binding.name == name) {
                    return ok<Result>(binding.form);
                }
            }

            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnboundSymbol>(forms_.span(form), name));
        }

        case FormKind::String:
        case FormKind::Integer:
        case FormKind::Float32:
        case FormKind::Float64:
        case FormKind::Boolean:
            return ok<Result>(form);
        case FormKind::RawLiteral:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::ExpectedANumericLiteral>(forms_.span(form)));
        case FormKind::List:
            break;
    }

    auto const children{forms_.children(form)};
    auto const operation{!children.empty() && children.front().kind() == FormKind::Symbol
                             ? tokens_.keyword(forms_.token(children.front()))
                             : std::nullopt};
    if (!operation) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(forms_.span(form)));
    }

    switch (*operation) {
        case LanguageKeyword::Splice:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::SpliceRequiresASiblingExpansionContext>(
                    forms_.span(form)));
        case LanguageKeyword::ForList:
            return collect(form, children, bindings);
        case LanguageKeyword::Quote:
        case LanguageKeyword::Quasiquote: {
            if (children.size() != 2) {
                return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                    forms_.span(form)));
            }

            auto const operand{children[1]};
            if (operation == LanguageKeyword::Quote || operand.is_leaf()) {
                return ok<Result>(operand);
            }

            auto const parts{forms_.children(operand)};
            auto const head{!parts.empty() && parts.front().kind() == FormKind::Symbol
                                ? tokens_.keyword(forms_.token(parts.front()))
                                : std::nullopt};
            if (head != LanguageKeyword::Unquote && head != LanguageKeyword::UnquoteSplicing) {
                return quasiquote(operand, parts, bindings);
            }

            if (parts.size() != 2) {
                return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                    forms_.span(operand)));
            }

            if (head == LanguageKeyword::UnquoteSplicing) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresAQuasiquotedList>(
                        forms_.span(operand)));
            }

            return evaluate(parts[1], bindings);
        }
        case LanguageKeyword::Unquote:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnquoteOutsideQuasiquote>(forms_.span(form)));
        case LanguageKeyword::UnquoteSplicing:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresAQuasiquotedList>(
                    forms_.span(form)));
        default:
            return err<Result>(
                diagnostics_.add<DiagnosticKind::UnknownEvaluationForm>(forms_.span(form)));
    }
}

auto MacroEvaluator::collect(FormId form,
                             std::span<FormId const> children,
                             ioj::FrameArray<Binding>& bindings) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    if (children.size() != 3) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedForListPatternSequenceBody>(
            forms_.span(form)));
    }

    auto const clause{children[1]};
    auto const parts{clause.kind() == FormKind::List ? forms_.children(clause)
                                                     : std::span<FormId const>{}};
    if (parts.size() != 2) {
        return err<Result>(diagnostics_.add<DiagnosticKind::ExpectedPatternSequenceInForList>(
            forms_.span(clause)));
    }

    auto const pattern{parts[0]};
    auto const sequence{parts[1]};
    auto const body{children[2]};
    auto const destructure{pattern.kind() == FormKind::List};
    auto const fields{destructure ? forms_.children(pattern) : std::span{&pattern, 1}};
    ioj::FrameArray<StringId> names;
    for (auto field : fields) {
        if (field.kind() != FormKind::Symbol ||
            std::ranges::contains(names.view(), tokens_.text_id(forms_.token(field)))) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::ExpectedADistinctBindingNameInForList>(
                    forms_.span(field)));
        }

        auto const name{forms_.identifier(diagnostics_, field, "for/list binding")};
        RETURN_IF_ERROR(name);
        names.push_back(*name);
    }

    auto const rows{evaluate(sequence, bindings)};
    RETURN_IF_ERROR(rows);
    if (rows->kind() != FormKind::List) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::ForListRequiresListSyntax>(forms_.span(sequence)));
    }

    auto const sequence_rows{forms_.children(*rows)};
    auto const outer_size{bindings.size()};
    auto const width{names.size()};
    ioj::FrameArray<FormId> results;
    results.reserve(static_cast<std::uint32_t>(sequence_rows.size()));

    for (auto const row : sequence_rows) {
        if (destructure) {
            auto const list{row.kind() == FormKind::List};
            auto const values{list ? forms_.children(row) : std::span<FormId const>{}};
            if (!list || values.size() != width) {
                return err<Result>(diagnostics_.add<DiagnosticKind::ForListExpectsARowWithFields>(
                    forms_.span(row), width));
            }

            for (std::uint32_t j{}; j < width; ++j) {
                bindings.push_back({names[j], values[j]});
            }
        } else {
            bindings.push_back({names[0], row});
        }

        auto const result{evaluate(body, bindings)};
        bindings.resize(outer_size);
        RETURN_IF_ERROR(result);
        results.push_back(*result);
    }

    return ok<Result>(forms_.add_list(forms_.token(form), results.view(), forms_.span(form)));
}

auto MacroEvaluator::quasiquote(FormId form,
                                std::span<FormId const> original,
                                ioj::FrameArray<Binding>& bindings) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    ioj::FrameArray<FormId> children;
    bool changed{};
    for (std::size_t i{}; i < original.size(); ++i) {
        auto const child{original[i]};
        if (child.is_leaf()) {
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
                            forms_.span(child)));
                }

                return err<Result>(diagnostics_.add<DiagnosticKind::QuotationRequiresOneOperand>(
                    forms_.span(child)));
            }

            ASSIGN_OR_RETURN(expanded, evaluate(parts[1], bindings));
            if (splice && expanded.kind() != FormKind::List) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::UnquoteSplicingRequiresListSyntax>(
                        forms_.span(child)));
            }
        } else {
            ASSIGN_OR_RETURN(expanded, quasiquote(child, parts, bindings));
        }

        if (!changed && (splice || child != expanded)) {
            children.reserve(static_cast<std::uint32_t>(original.size()));
            for (auto const prefix : original.first(i)) {
                children.push_back(prefix);
            }
            changed = true;
        }

        if (splice) {
            for (auto const element : forms_.children(expanded)) {
                children.push_back(element);
            }
        } else if (changed) {
            children.push_back(expanded);
        }
    }

    return ok<Result>(
        changed ? forms_.add_list(forms_.token(form), children.view(), forms_.span(form)) : form);
}

auto MacroEvaluator::expand_form(ModuleLookups const& module_lookups,
                                 FormId form,
                                 unsigned depth,
                                 bool authored_root,
                                 ExpansionId trace,
                                 ioj::FrameArray<FormId>& output,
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
                                 ioj::FrameArray<FormId>& output,
                                 std::size_t& steps) -> DiagnosticId {
    using Result = DiagnosticId;

    while (true) {
        if ((trace != ExpansionId{} && ++steps > 100000) || depth > 128) {
            return diagnostics_
                .add<DiagnosticKind::RecursiveMacroExpansionOrExpansionLimitExceeded>(
                    forms_.token_span(form));
        }

        if (form.is_leaf()) {
            output.push_back(traced_syntax(form, trace));
            return {};
        }

        auto const children{forms_.children(form)};
        if (children.empty() || children.front().kind() != FormKind::Symbol) {
            return expand_list(module_lookups, form, children, false, depth, trace, output, steps);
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
                forms_.token_span(form));
        }

        if (authored_root && head == LanguageKeyword::Macro) {
            return {};
        }

        if (authored_root && head == LanguageKeyword::Definition) {
            return expand_list(module_lookups, form, children, true, depth, trace, output, steps);
        }

        if ((head && is_module_form(*head)) || head == LanguageKeyword::Include) {
            return diagnostics_.add<DiagnosticKind::UnexpectedBindingForm>(forms_.token_span(form));
        }

        if (head == LanguageKeyword::Splice) {
            for (auto const child : children.subspan(1)) {
                RETURN_IF_ERROR(
                    expand_form(module_lookups, child, depth, false, trace, output, steps));
            }

            return {};
        }

        auto const name{tokens_.text_id(head_token)};
        ModuleId const module{tokens_.span(head_token).file};
        auto const id{module_lookups.try_lookup(tokens_, module, name)};
        if (!id) {
            return expand_list(module_lookups, form, children, false, depth, trace, output, steps);
        }

        assert(module_lookups.keyword(*id) == LanguageKeyword::Macro);
        auto const macro{module_lookups.form(*id)};
        ASSIGN_OR_RETURN(form, evaluate_macro(form, name, macro, trace));
        authored_root = false;
        ++depth;
    }
}

auto MacroEvaluator::expand_list(ModuleLookups const& module_lookups,
                                 FormId form,
                                 std::span<FormId const> original,
                                 bool binding,
                                 unsigned depth,
                                 ExpansionId trace,
                                 ioj::FrameArray<FormId>& output,
                                 std::size_t& steps) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const start{output.size()};

    for (std::size_t i{}; i < original.size(); ++i) {
        auto const child{original[i]};
        if (binding && i < 2) {
            output.push_back(child);
            continue;
        }

        RETURN_IF_ERROR(expand_form(module_lookups, child, depth, false, trace, output, steps));
    }

    auto const children{output.view().subspan(start)};
    if (binding && children.size() != original.size()) {
        return diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(forms_.token_span(form));
    }

    auto result{form};
    if (trace != ExpansionId{} || !std::ranges::equal(children, original)) {
        if (!children.empty() && original.front().kind() == FormKind::List &&
            children.front().kind() == FormKind::Symbol) {
            auto const head{tokens_.keyword(forms_.token(children.front()))};
            if (head && (is_module_form(*head) || *head == LanguageKeyword::Include)) {
                return diagnostics_.add<DiagnosticKind::UnexpectedBindingForm>(
                    forms_.token_span(children.front()));
            }
        }

        auto list_span{forms_.span(form)};
        if (trace != ExpansionId{}) {
            list_span.expansion = trace;
        }

        result = forms_.add_list(forms_.token(form), children, list_span);
    }

    output.resize(start);
    output.push_back(result);

    return {};
}
}
