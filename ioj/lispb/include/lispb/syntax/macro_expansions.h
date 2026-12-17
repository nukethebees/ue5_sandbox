#pragma once

#include <lispb/indices.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_span.h>

#include <string>
#include <vector>

namespace lispb {

class MacroExpansions {
  public:
    [[nodiscard]] auto add(StringId name, SourceSpan invocation, SourceSpan definition)
        -> ExpansionId;
    [[nodiscard]] auto text(Sources const& sources, ExpansionId expansion) const -> std::string;
    void clear();

  private:
    std::vector<StringId> names_{{}};
    std::vector<SourceSpan> invocations_{{}};
    std::vector<SourceSpan> definitions_{{}};
};

}
