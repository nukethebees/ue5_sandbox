#include <lispb/diagnostics.h>

#include <ioj/enum_traits.h>

#include <lispb/strings.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>

#include <array>
#include <concepts>
#include <format>
#include <limits>
#include <utility>
namespace lispb {
auto Diagnostics::index(DiagnosticId id) const -> std::size_t {
    ioj::require(id.value && id.value <= size(), "Invalid diagnostic ID");
    return id.value - 1;
}
auto Diagnostics::intern(std::string_view text) -> StringId {
    return store_.intern(text);
}
auto Diagnostics::append(DiagnosticKind kind, SourceSpan span, DiagnosticId cause) -> FailureId {
    ioj::require(cause.value <= size() && size() < std::numeric_limits<std::uint32_t>::max(),
                 "Invalid diagnostic link or capacity");
    kinds_.push_back(kind);
    severities_.push_back(DiagnosticSeverity::error);
    spans_.push_back(span);
    causes_.push_back(cause);
    return FailureId::make(DiagnosticId{static_cast<std::uint32_t>(size())});
}
void Diagnostics::clear() {
    kinds_.clear();
    severities_.clear();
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
void DiagnosticReader::finish() const {
    ioj::require(
        position_ == diagnostics_.size() && strings_ == diagnostics_.strings_.size() &&
            keywords_ == diagnostics_.keywords_.size() && int32s_ == diagnostics_.int32s_.size() &&
            uint32s_ == diagnostics_.uint32s_.size() && uint64s_ == diagnostics_.uint64s_.size() &&
            floats_ == diagnostics_.floats_.size() && doubles_ == diagnostics_.doubles_.size() &&
            magnitudes_ == diagnostics_.magnitudes_.size() &&
            characters_ == diagnostics_.characters_.size(),
        "Diagnostic stream length mismatch");
}
namespace {
template <DiagnosticKind kind>
auto display_argument(Strings const& strings, auto value) {
    if constexpr (std::same_as<decltype(value), StringId>) {
        return strings.view(value);
    } else if constexpr (std::same_as<decltype(value), LanguageKeyword>) {
        return to_serialized_string(value);
    } else if constexpr (std::same_as<decltype(value), SignedMagnitude>) {
        return to_string(value);
    } else if constexpr (std::floating_point<decltype(value)> &&
                         kind != DiagnosticKind::float32_division_by_zero &&
                         kind != DiagnosticKind::float64_division_by_zero) {
        return format_float_literal(value);
    } else {
        return value;
    }
}
template <DiagnosticKind kind>
auto decode(DiagnosticReader& reader, Strings const& strings) -> std::string {
    static_assert(
        int{is_diagnostic_magnitude_keyword(kind)} + int{is_diagnostic_float_keyword(kind)} +
            int{is_diagnostic_double_keyword(kind)} + int{is_diagnostic_string_float(kind)} +
            int{is_diagnostic_string_double(kind)} + int{is_diagnostic_string(kind)} +
            int{is_diagnostic_string_string(kind)} + int{is_diagnostic_string_string_string(kind)} +
            int{is_diagnostic_no_arguments(kind)} +
            int{is_diagnostic_string_int32_int32_int32(kind)} +
            int{is_diagnostic_string_uint64(kind)} + int{is_diagnostic_keyword_string(kind)} +
            int{is_diagnostic_keyword(kind)} + int{is_diagnostic_string_uint32_uint32(kind)} +
            int{is_diagnostic_string_string_uint64(kind)} +
            int{is_diagnostic_string_magnitude(kind)} + int{is_diagnostic_string_keyword(kind)} +
            int{is_diagnostic_int32_int32(kind)} + int{is_diagnostic_keyword_int32_uint64(kind)} +
            int{is_diagnostic_double_double(kind)} + int{is_diagnostic_float_float(kind)} +
            int{is_diagnostic_magnitude(kind)} + int{is_diagnostic_uint64_uint64(kind)} +
            int{is_diagnostic_keyword_uint64_uint64(kind)} + int{is_diagnostic_uint64(kind)} +
            int{is_diagnostic_keyword_uint64(kind)} + int{is_diagnostic_char(kind)} ==
        1);
    std::string result;
    reader.read<kind>([&](auto... args) {
        if constexpr (kind == DiagnosticKind::positional_count) {
            result = std::format(to_display_string(kind),
                                 display_argument<kind>(strings, args)...,
                                 args...[1] == 1 ? "" : "s");
        } else {
            result = std::format(to_display_string(kind), display_argument<kind>(strings, args)...);
        }
    });
    return result;
}
template <std::size_t... indices>
constexpr auto decoders(std::index_sequence<indices...>) {
    return std::array{&decode<static_cast<DiagnosticKind>(indices + 1)>...};
}
}
auto DiagnosticReader::next_message() -> std::string {
    static constexpr auto table{decoders(
        std::make_index_sequence<std::to_underlying(ioj::enum_range<DiagnosticKind>.max)>{})};
    auto const kind{diagnostics_.kind(DiagnosticId{position_ + 1})};
    auto const number{std::to_underlying(kind)};
    ioj::require(number && number <= table.size(), "Unknown diagnostic kind");
    return table[number - 1](*this, diagnostics_.store_);
}
auto Diagnostics::message(DiagnosticId id) const -> std::string {
    DiagnosticReader reader{*this};
    auto const count{index(id)};
    for (std::size_t i{}; i < count; ++i) {
        reader.next_message();
    }
    return reader.next_message();
}
auto Diagnostics::render(Sources const& sources) const -> std::vector<std::string> {
    DiagnosticReader reader{*this};
    std::vector<std::string> messages;
    std::vector<unsigned char> linked(size());
    auto const count{size()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const id{DiagnosticId{i + 1}};
        auto const location{span(id)};
        auto const prefix{location.file.value ? format_location(sources, location) + ": "
                                              : std::string{}};
        messages.push_back(prefix + "error: " + reader.next_message() +
                           sources.expansion_text(location));
        if (auto const parent{cause(id)}; parent.value) {
            linked[index(parent)] = 1;
        }
    }
    reader.finish();
    std::vector<std::string> result;
    for (std::uint32_t i{}; i < count; ++i) {
        if (linked[i]) {
            continue;
        }
        for (auto id{DiagnosticId{i + 1}}; id.value && !messages[index(id)].empty();
             id = cause(id)) {
            result.push_back(std::exchange(messages[index(id)], {}));
        }
    }
    return result;
}
}
