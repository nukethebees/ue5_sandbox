#pragma once

#include <lispb/diagnostic_severity.h>
#include <lispb/indices.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class Sources;
}

namespace lispb {

class Diagnostics {
  public:
    explicit Diagnostics(Strings& strings);
    auto add(DiagnosticSeverity severity, lispb::SourceSpan span, std::string_view message)
        -> DiagnosticId;
    [[noreturn]] void
        fail(lispb::Sources const& sources, lispb::SourceSpan span, std::string_view message);
    auto size() const -> std::size_t;
    auto severity(DiagnosticId id) const -> DiagnosticSeverity;
    auto span(DiagnosticId id) const -> lispb::SourceSpan;
    auto message(DiagnosticId id) const -> std::string_view;
    auto format(DiagnosticId id, lispb::Sources const& sources) const -> std::string;
    void set_expansion(DiagnosticId id, lispb::ExpansionId expansion);
    void clear();
  private:
    Strings& strings_;
    std::vector<DiagnosticSeverity> severities_;
    std::vector<lispb::SourceSpan> spans_;
    std::vector<StringId> messages_;
};

}
