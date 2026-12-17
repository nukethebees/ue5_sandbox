#pragma once

#include <lispb/error_or.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>

namespace lispb {
class Evaluator;

[[nodiscard]] auto expand_source(Diagnostics& diagnostics,
                                 Sources& sources,
                                 MacroExpansions& expansions,
                                 Tokens& tokens,
                                 Forms& forms,
                                 Evaluator& evaluator,
                                 SourceFileId file) -> ErrorOr<HandleRange>;
[[nodiscard]] auto read_forms(Diagnostics& diagnostics,
                              Sources& sources,
                              Tokens& tokens,
                              Forms& forms,
                              SourceFileId file) -> ErrorOr<HandleRange>;
[[nodiscard]] auto expand_expression(Diagnostics& diagnostics,
                                     Sources& sources,
                                     MacroExpansions& expansions,
                                     Tokens& tokens,
                                     Forms& forms,
                                     Evaluator& evaluator,
                                     FormId form) -> ErrorOr<FormId>;
[[nodiscard]] auto expand_forms(Diagnostics& diagnostics,
                                Sources& sources,
                                MacroExpansions& expansions,
                                Tokens& tokens,
                                Forms& forms,
                                Evaluator& evaluator,
                                HandleRange roots) -> ErrorOr<HandleRange>;

}
