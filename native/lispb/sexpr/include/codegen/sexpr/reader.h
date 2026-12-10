#pragma once

#include <codegen/sexpr/handle_range.h>
#include <codegen/sexpr/indices.h>

namespace lispb::codegen::sexpr {
class Syntax;

[[nodiscard]] auto expand_source(Syntax& syntax, SourceFileId file) -> HandleRange;
[[nodiscard]] auto read_forms(Syntax& syntax, SourceFileId file) -> HandleRange;
[[nodiscard]] auto expand_expression(Syntax& syntax, FormId form) -> FormId;
[[nodiscard]] auto expand_forms(Syntax& syntax, HandleRange roots) -> HandleRange;

}
