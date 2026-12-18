#include <lispb/syntax/reader.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/parser.h>
#include <lispb/syntax/sources.h>

#include <utility>

namespace lispb {

auto Evaluator::expand_source(SourceFileId file) -> ErrorOr<HandleRange> {
    using Result = ErrorOr<HandleRange>;

    auto read_forms_result{read_forms(diagnostics_, sources_, tokens_, forms_, file)};
    RETURN_IF_ERROR(read_forms_result);

    return expand_forms(*read_forms_result);
}

auto read_forms(Diagnostics& diagnostics,
                Sources const& sources,
                Tokens& tokens,
                Forms& forms,
                SourceFileId const file) -> ErrorOr<HandleRange> {
    using Result = ErrorOr<HandleRange>;

    if (auto const cached{forms.cached_forms(file)}; cached.has_value()) {
        return ok<Result>(*cached);
    }

    auto range_result{lex(diagnostics, sources, tokens, file)};
    RETURN_IF_ERROR(range_result);
    auto const range{*range_result};

    auto roots_result{Parser{diagnostics, sources.strings(), tokens, forms, range}.parse()};
    RETURN_IF_ERROR(roots_result);
    auto const roots{*roots_result};
    forms.cache_forms(file, roots);

    return ok<Result>(roots);
}

}
