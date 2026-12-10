#include <lispb/syntax/reader.h>

#include <lispb/syntax/lexer.h>
#include <lispb/syntax/syntax.h>
#include <lispb/syntax/syntax_parser.h>

namespace lispb {

auto expand_source(Syntax& syntax, SourceFileId file) -> HandleRange {
    return expand_forms(syntax, read_forms(syntax, file));
}

auto read_forms(Syntax& syntax, SourceFileId const file) -> HandleRange {
    if (auto const cached{syntax.cached_forms(file)}; cached.has_value()) {
        return *cached;
    }
    auto const tokens{lex(syntax, file)};
    auto const forms{SyntaxParser{syntax, tokens}.parse()};
    syntax.cache_forms(file, forms);
    return forms;
}

}
