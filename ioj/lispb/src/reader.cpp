#include <lispb/reader.h>

#include <ioj/index_span.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/forms.h>
#include <lispb/lexer.h>
#include <lispb/parser.h>
#include <lispb/sources.h>

#include <span>

namespace lispb {

auto Evaluator::expand_source(SourceFileId file) -> ErrorOr<ioj::IndexSpan> {
    using Result = ErrorOr<ioj::IndexSpan>;

    auto parsed{read_forms(diagnostics_, sources_, tokens_, forms_, file)};
    RETURN_IF_ERROR(parsed);

    std::span roots{&*parsed, 1};
    RETURN_IF_ERROR(bind_definitions(roots));
    RETURN_IF_ERROR(evaluate_definitions());
    RETURN_IF_ERROR(expand_macros(roots));
    return parsed;
}

auto read_forms(Diagnostics& diagnostics,
                Sources const& sources,
                Tokens& tokens,
                Forms& forms,
                SourceFileId const file) -> ErrorOr<ioj::IndexSpan> {
    using Result = ErrorOr<ioj::IndexSpan>;

    auto range_result{lex(diagnostics, sources, tokens, file)};
    RETURN_IF_ERROR(range_result);
    auto const range{*range_result};

    return Parser{diagnostics, sources.strings(), tokens, forms, range}.parse();
}

}
