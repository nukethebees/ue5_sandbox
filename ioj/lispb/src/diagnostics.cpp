#include <lispb/diagnostics.h>

#include <ioj/require.h>

#include <lispb/diagnostic_reader.h>
#include <lispb/macro_expansions.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>

#include <limits>
#include <utility>
namespace lispb {

auto Diagnostics::index(DiagnosticId id) const -> std::size_t {
    ioj::require(id.value < size(), "Invalid diagnostic ID");
    return id.value;
}

auto Diagnostics::intern(std::string_view text) -> StringId {
    return store_.intern(text);
}

auto Diagnostics::append(DiagnosticKind kind, SourceSpan span, DiagnosticId cause) -> FailureId {
    ioj::require((cause == DiagnosticId{} || cause.value < size()) &&
                     size() < std::numeric_limits<std::uint32_t>::max(),
                 "Invalid diagnostic link or capacity");

    auto const id{DiagnosticId{static_cast<std::uint32_t>(size())}};
    kinds_.push_back(kind);
    spans_.push_back(span);
    causes_.push_back(cause);

    return FailureId::make(id);
}

void Diagnostics::clear() {
    kinds_.clear();
    spans_.clear();
    causes_.clear();
    strings_.clear();
    keywords_.clear();
    int32s_.clear();
    uint32s_.clear();
    uint64s_.clear();
    floats_.clear();
    doubles_.clear();
    magnitudes_.clear();
    characters_.clear();
}

auto Diagnostics::message(DiagnosticId id) const -> std::string {
    DiagnosticReader reader{*this};
    auto const count{index(id)};

    for (std::size_t i{}; i < count; ++i) {
        reader.next_message();
    }

    return reader.next_message();
}

auto Diagnostics::render(Sources const& sources, MacroExpansions const& expansions) const
    -> std::vector<std::string> {
    DiagnosticReader reader{*this};
    std::vector<std::string> messages;
    std::vector<unsigned char> linked(size());
    auto const count{size()};

    for (std::uint32_t i{}; i < count; ++i) {
        auto const id{DiagnosticId{i}};
        auto const location{span(id)};
        auto const prefix{location.file != SourceFileId{}
                              ? format_location(sources, location) + ": "
                              : std::string{}};
        messages.push_back(prefix + "error: " + reader.next_message() +
                           expansions.text(sources, location.expansion));

        if (auto const parent{cause(id)}; parent != DiagnosticId{}) {
            linked[parent.value] = 1;
        }
    }

    reader.finish();
    std::vector<std::string> result;

    for (std::uint32_t i{}; i < count; ++i) {
        if (linked[i]) {
            continue;
        }

        for (auto id{DiagnosticId{i}}; id != DiagnosticId{} && !messages[id.value].empty();
             id = cause(id)) {
            result.push_back(std::exchange(messages[id.value], {}));
        }
    }

    return result;
}
}
