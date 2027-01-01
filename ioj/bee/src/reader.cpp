#include <bee/reader.h>

#include <bee/error_or.h>
#include <bee/lexer.h>
#include <bee/parser.h>
#include <bee/sources.h>
#include <bee/syntax_indices.h>

namespace bee {

auto read_forms(Diagnostics& diagnostics,
                ioj::Strings& strings,
                Sources const& sources,
                Tokens& tokens,
                Forms& forms,
                SourceFileId const file) -> ErrorOr<FormSpan> {
    using Result = ErrorOr<FormSpan>;

    auto token_span_result{lex(diagnostics, strings, sources, tokens, file)};
    RETURN_IF_ERROR(token_span_result);
    auto const token_span{*token_span_result};

    return Parser{diagnostics, strings, tokens, forms, token_span}.parse();
}

}
