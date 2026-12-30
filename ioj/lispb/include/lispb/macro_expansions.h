#pragma once

#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <lispb/indices.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <string>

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
    ioj::VirtualArray<StringId> names_;
    ioj::VirtualArray<SourceSpan> invocations_;
    ioj::VirtualArray<SourceSpan> definitions_;
};

}
