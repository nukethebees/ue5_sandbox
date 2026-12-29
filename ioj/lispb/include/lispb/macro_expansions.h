#pragma once

#include <ioj/string_id.h>

#include <lispb/indices.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <string>
#include <vector>

namespace lispb {

class MacroExpansions {
  public:
    [[nodiscard]] auto add(StringId name, SourceSpan invocation, SourceSpan definition)
        -> ExpansionId;
    [[nodiscard]] auto text(ioj::Strings const& strings,
                            Sources const& sources,
                            ExpansionId expansion) const -> std::string;
    void clear();

  private:
    std::vector<StringId> names_;
    std::vector<SourceSpan> invocations_;
    std::vector<SourceSpan> definitions_;
};

}
