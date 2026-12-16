#pragma once

#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>

namespace lispb {
class Evaluator;

[[nodiscard]] auto expand_source(Sources& sources,
                                 Tokens& tokens,
                                 Forms& forms,
                                 Evaluator& evaluator,
                                 SourceFileId file) -> HandleRange;
[[nodiscard]] auto read_forms(Sources& sources, Tokens& tokens, Forms& forms, SourceFileId file)
    -> HandleRange;
[[nodiscard]] auto expand_expression(
    Sources& sources, Tokens& tokens, Forms& forms, Evaluator& evaluator, FormId form) -> FormId;
[[nodiscard]] auto expand_forms(Sources& sources,
                                Tokens& tokens,
                                Forms& forms,
                                Evaluator& evaluator,
                                HandleRange roots) -> HandleRange;

}
