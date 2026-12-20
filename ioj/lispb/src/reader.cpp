#include <lispb/reader.h>

#include <lispb/error_or.h>
#include <lispb/lexer.h>
#include <lispb/parser.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>

namespace lispb {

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
