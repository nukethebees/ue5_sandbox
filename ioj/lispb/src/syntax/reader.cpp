#include <lispb/syntax/reader.h>

#include <lispb/syntax/lexer.h>
#include <lispb/syntax/parser.h>
#include <lispb/syntax/syntax.h>

namespace lispb {

auto expand_source(Syntax& syntax, Evaluator& evaluator, SourceFileId file) -> HandleRange {
    return expand_forms(syntax, evaluator, read_forms(syntax, file));
}

auto read_forms(Syntax& syntax, SourceFileId const file) -> HandleRange {
    if (auto const cached{syntax.cached_forms(file)}; cached.has_value()) {
        return *cached;
    }
    auto const range{lex(syntax.sources(), syntax.tokens(), file)};
    auto const forms{Parser{syntax, range}.parse()};
    syntax.cache_forms(file, forms);
    return forms;
}

}
