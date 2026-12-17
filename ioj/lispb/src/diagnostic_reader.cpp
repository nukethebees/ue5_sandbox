#include <lispb/diagnostic_reader.h>

#include <ioj/enum_traits.h>
#include <ioj/require.h>

#include <lispb/diagnostic_kind.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/tokens.h>

#include <array>
#include <concepts>
#include <cstddef>
#include <format>
#include <string>
#include <utility>

namespace lispb {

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

}
