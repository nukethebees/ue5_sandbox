#include <lispb/syntax/reader.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/parser.h>

#include <utility>

namespace lispb {

auto expand_source(Diagnostics& diagnostics,
                   Sources& sources,
                   Tokens& tokens,
                   Forms& forms,
                   Evaluator& evaluator,
                   SourceFileId file) -> ErrorOr<HandleRange> {
    using Result = ErrorOr<HandleRange>;

    auto read_forms_result{read_forms(diagnostics, sources, tokens, forms, file)};
    if (!read_forms_result) {
        return ioj::err<Result>(read_forms_result.error());
    }
    return expand_forms(diagnostics, sources, tokens, forms, evaluator, *read_forms_result);
}

auto read_forms(Diagnostics& diagnostics,
                Sources& sources,
                Tokens& tokens,
                Forms& forms,
                SourceFileId const file) -> ErrorOr<HandleRange> {
    using Result = ErrorOr<HandleRange>;

    if (auto const cached{forms.cached_forms(file)}; cached.has_value()) {
        return ioj::ok<Result>(*cached);
    }
    auto range_result{lex(diagnostics, sources, tokens, file)};
    if (!range_result) {
        return ioj::err<Result>(range_result.error());
    }
    auto const range{*range_result};
    auto roots_result{Parser{diagnostics, sources.strings(), tokens, forms, range}.parse()};
    if (!roots_result) {
        return ioj::err<Result>(roots_result.error());
    }
    auto const roots{*roots_result};
    forms.cache_forms(file, roots);
    return ioj::ok<Result>(roots);
}

}
