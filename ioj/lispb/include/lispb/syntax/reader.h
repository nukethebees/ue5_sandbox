#pragma once

#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>

namespace lispb {
class Syntax;
class Evaluator;

[[nodiscard]] auto expand_source(Syntax& syntax, Evaluator& evaluator, SourceFileId file)
    -> HandleRange;
[[nodiscard]] auto read_forms(Syntax& syntax, SourceFileId file) -> HandleRange;
[[nodiscard]] auto expand_expression(Syntax& syntax, Evaluator& evaluator, FormId form) -> FormId;
[[nodiscard]] auto expand_forms(Syntax& syntax, Evaluator& evaluator, HandleRange roots)
    -> HandleRange;

}
