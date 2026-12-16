#include <lispb/syntax/reader.h>

#include <lispb/syntax/forms.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/parser.h>

namespace lispb {

auto expand_source(Sources& sources,
                   Tokens& tokens,
                   Forms& forms,
                   Evaluator& evaluator,
                   SourceFileId file) -> HandleRange {
    return expand_forms(
        sources, tokens, forms, evaluator, read_forms(sources, tokens, forms, file));
}

auto read_forms(Sources& sources, Tokens& tokens, Forms& forms, SourceFileId const file)
    -> HandleRange {
    if (auto const cached{forms.cached_forms(file)}; cached.has_value()) {
        return *cached;
    }
    auto const range{lex(sources, tokens, file)};
    auto const roots{Parser{range}.parse(sources, tokens, forms)};
    forms.cache_forms(file, roots);
    return roots;
}

}
