#pragma once

#include <ioj/require.h>
#include <ioj/string_id.h>
#include <ioj/string_view.h>

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <source_location>
#include <string_view>

namespace ioj {

static_assert(sizeof(StringId) == 4);

namespace detail {
inline constexpr std::string_view identifier_alphabet{
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"};
static_assert(identifier_alphabet.size() == 64);

[[nodiscard]] constexpr auto identifier_code(unsigned char byte) noexcept -> std::uint32_t {
    if (byte >= 'a' && byte <= 'z') {
        return byte - 'a';
    }
    if (byte >= 'A' && byte <= 'Z') {
        return byte - 'A' + 26;
    }
    if (byte >= '0' && byte <= '9') {
        return byte - '0' + 52;
    }

    switch (byte) {
        case '-':
            return 62;
        case '_':
            return 63;
        default:
            return 64;
    }
}

[[nodiscard]] constexpr auto external_string_id(std::uint32_t index) noexcept -> StringId {
    return StringId{index, StringIdKind::External};
}

[[nodiscard]] constexpr auto is_external(StringId id) noexcept -> bool {
    return id.kind() == StringIdKind::External && id.payload() != 0;
}

[[nodiscard]] constexpr auto
    decode_lanes(std::uint32_t bits, unsigned width, std::uint32_t length) noexcept -> StringView {
    std::array<char, 5> buffer{};
    auto const mask{(1u << width) - 1};
    for (std::uint32_t i{}; i < length; ++i) {
        auto const lane{bits & mask};
        buffer[i] = width == 6 ? identifier_alphabet[lane] : static_cast<char>(lane);
        bits >>= width;
    }

    return {buffer.data(), length};
}

// Only a nonzero external index requires repository storage.
[[nodiscard]] constexpr auto decode_embedded(StringId id) noexcept -> std::optional<StringView> {
    switch (id.raw_value() >> ShortStringPayload::kind_layout.offset) {
        case 0:
        case 1:
        case 2:
        case 3:
            if (id == StringId{}) {
                return StringView{};
            }
            return std::nullopt;
        case 4:
        case 5:
        case 6:
        case 7:
            return decode_lanes(id.payload(), 6, 5);
        case 8: {
            auto const bits{ShortStringPayload::from_raw(id.payload()).bytes()};
            auto const length{bits >> 24};
            assert(length >= 1 && length <= 3);

            return decode_lanes(bits, 8, length);
        }
        case 9:
            return decode_lanes(ShortStringPayload::from_raw(id.payload()).ascii(), 7, 4);
        default:
            require_failed("Reserved string ID", std::source_location::current());
    }
}
} // namespace detail

[[nodiscard]] constexpr auto try_encode_embedded(std::string_view text) noexcept
    -> std::optional<StringId> {
    auto const length{text.size()};
    if (length == 0) {
        return StringId{};
    }
    if (length > 5) {
        return std::nullopt;
    }

    auto const width{length == 5 ? 6u : length == 4 ? 7u : 8u};
    std::uint32_t bits{};
    for (std::size_t i{}; i < length; ++i) {
        auto const byte{static_cast<unsigned char>(text[i])};
        auto const lane{length == 5 ? detail::identifier_code(byte)
                                    : static_cast<std::uint32_t>(byte)};
        if (lane >= (1u << width)) {
            return std::nullopt;
        }

        bits |= lane << (i * width);
    }

    if (length == 5) {
        return StringId{bits, StringIdKind::Identifier};
    }

    auto const payload{length == 4 ? ShortStringPayload::make_ascii(bits)
                                   : ShortStringPayload::make_bytes(
                                         bits | (static_cast<std::uint32_t>(length) << 24))};
    return StringId{payload.raw_value(), StringIdKind::ShortString};
}

namespace common_string_ids {
inline constexpr std::array<std::string_view, 4> texts{
    "packed-record", "tagged-union", "integer-scalar", "export-cpp"};

static_assert([] {
    constexpr auto count{texts.size()};
    for (std::size_t i{}; i < count; ++i) {
        if (try_encode_embedded(texts[i])) {
            return false;
        }
        for (std::size_t j{}; j < i; ++j) {
            if (texts[i] == texts[j]) {
                return false;
            }
        }
    }
    return true;
}());

inline constexpr auto ids{[] {
    std::array<StringId, texts.size()> result{};
    constexpr auto count{texts.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        result[i] = detail::external_string_id(i + 1);
    }
    return result;
}()};

inline constexpr auto packed_record{ids[0]};
inline constexpr auto tagged_union{ids[1]};
inline constexpr auto integer_scalar{ids[2]};
inline constexpr auto export_cpp{ids[3]};
} // namespace common_string_ids
} // namespace ioj
