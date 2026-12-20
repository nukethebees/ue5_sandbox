#include <lispb/reader.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/forms.h>
#include <lispb/lexer.h>
#include <lispb/parser.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>

#include <span>

namespace lispb {

auto Evaluator::expand_source(SourceFileId file) -> ErrorOr<FormSpan> {
    using Result = ErrorOr<FormSpan>;

    auto root_form_span{read_forms(diagnostics_, sources_, tokens_, forms_, file)};
    RETURN_IF_ERROR(root_form_span);

    std::span root_form_spans{&*root_form_span, 1};
    RETURN_IF_ERROR(bind_definitions(root_form_spans));
    RETURN_IF_ERROR(evaluate_definitions());
    RETURN_IF_ERROR(expand_macros(root_form_spans));
    return root_form_span;
}

auto read_forms(Diagnostics& diagnostics,
                Sources const& sources,
                Tokens& tokens,
                Forms& forms,
                SourceFileId const file) -> ErrorOr<FormSpan> {
    using Result = ErrorOr<FormSpan>;

    auto token_span_result{lex(diagnostics, sources, tokens, file)};
    RETURN_IF_ERROR(token_span_result);
    auto const token_span{*token_span_result};

    return Parser{diagnostics, sources.strings(), tokens, forms, token_span}.parse();
}

}
