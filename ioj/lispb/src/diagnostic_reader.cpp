#include <lispb/diagnostic_reader.h>

#include <ioj/enum_traits.h>
#include <ioj/string_encoding.h>
#include <ioj/strings.h>

#include <lispb/diagnostic_kind.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/tokens.h>

#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <format>
#include <string>
#include <utility>

namespace lispb {

void DiagnosticReader::finish() const {
    assert(position_ == diagnostics_.size() && strings_ == diagnostics_.strings_.size() &&
           keywords_ == diagnostics_.keywords_.size() && int32s_ == diagnostics_.int32s_.size() &&
           uint32s_ == diagnostics_.uint32s_.size() && uint64s_ == diagnostics_.uint64s_.size() &&
           floats_ == diagnostics_.floats_.size() && doubles_ == diagnostics_.doubles_.size() &&
           magnitudes_ == diagnostics_.magnitudes_.size() &&
           characters_ == diagnostics_.characters_.size());
}

namespace {

template <DiagnosticKind kind>
auto display_argument(ioj::Strings const& strings, auto value, ioj::StringDecodeBuffer& buffer) {
    if constexpr (std::same_as<decltype(value), StringId>) {
        return strings.view(value, buffer);
    } else if constexpr (std::same_as<decltype(value), LanguageKeyword>) {
        return to_serialized_string(value);
    } else if constexpr (std::same_as<decltype(value), SignedMagnitude>) {
        return to_string(value);
    } else if constexpr (std::floating_point<decltype(value)> &&
                         kind != DiagnosticKind::Float32DivisionByZero &&
                         kind != DiagnosticKind::Float64DivisionByZero) {
        return format_float_literal(value);
    } else {
        return value;
    }
}

template <DiagnosticKind kind>
auto decode(DiagnosticReader& reader, ioj::Strings const& strings) -> std::string {
    std::string result;
    reader.read<kind>([&](auto... args) {
        std::array<ioj::StringDecodeBuffer, sizeof...(args)> buffers;
        [&]<std::size_t... indices>(std::index_sequence<indices...>) {
            if constexpr (kind == DiagnosticKind::PositionalCount) {
                result = std::format(to_display_string(kind),
                                     display_argument<kind>(strings, args, buffers[indices])...,
                                     args...[1] == 1 ? "" : "s");
            } else {
                result = std::format(to_display_string(kind),
                                     display_argument<kind>(strings, args, buffers[indices])...);
            }
        }(std::make_index_sequence<sizeof...(args)>{});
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
    auto const kind{diagnostics_.kind(DiagnosticId{position_})};
    auto const number{std::to_underlying(kind)};
    assert(number && number <= table.size());

    return table[number - 1](*this, diagnostics_.store_);
}

}
