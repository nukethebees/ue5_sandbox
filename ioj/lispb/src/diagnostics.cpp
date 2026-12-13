#include <lispb/diagnostics.h>

#include <lispb/strings.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>

#include <cstdint>
#include <format>

namespace lispb {

Diagnostics::Diagnostics(Strings& strings)
    : strings_{strings} {}
auto Diagnostics::add(DiagnosticSeverity severity, lispb::SourceSpan span, std::string_view message)
    -> DiagnosticId {
    auto const id{DiagnosticId{static_cast<std::uint32_t>(messages_.size())}};
    auto const text{strings_.intern(message)};
    severities_.push_back(severity);
    spans_.push_back(span);
    messages_.push_back(text);
    return id;
}
void Diagnostics::fail(lispb::Sources const& sources,
                       lispb::SourceSpan span,
                       std::string_view message) {
    throw lispb::SourceError{*this, sources, add(DiagnosticSeverity::error, span, message)};
}
auto Diagnostics::size() const -> std::size_t {
    return messages_.size();
}
auto Diagnostics::severity(DiagnosticId id) const -> DiagnosticSeverity {
    return severities_[id.value];
}
auto Diagnostics::span(DiagnosticId id) const -> lispb::SourceSpan {
    return spans_[id.value];
}
auto Diagnostics::message(DiagnosticId id) const -> std::string_view {
    return strings_.view(messages_[id.value]);
}
auto Diagnostics::format(DiagnosticId id, lispb::Sources const& sources) const -> std::string {
    auto const location{span(id)};
    auto result{location.file.value != 0
                    ? std::format("{}: ", lispb::format_location(sources, location))
                    : std::string{}};
    switch (severity(id)) {
        case DiagnosticSeverity::note:
            result += "note: ";
            break;
        case DiagnosticSeverity::warning:
            result += "warning: ";
            break;
        case DiagnosticSeverity::error:
            result += "error: ";
            break;
    }
    result += message(id);
    result += sources.expansion_text(location);
    return result;
}
void Diagnostics::set_expansion(DiagnosticId id, lispb::ExpansionId expansion) {
    spans_[id.value].expansion = expansion;
}
void Diagnostics::clear() {
    severities_.clear();
    spans_.clear();
    messages_.clear();
}

}
