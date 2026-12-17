#pragma once

#include <compare>
#include <concepts>
#include <cstdint>
#include <string>
#include <type_traits>

namespace lispb {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct SignedMagnitude {
    constexpr SignedMagnitude() = default;

    template <std::integral T>
        requires (!std::same_as<std::remove_cv_t<T>, bool> && sizeof(T) <= sizeof(std::uint64_t))
    constexpr SignedMagnitude(T const value) {
        if constexpr (std::is_signed_v<T>) {
            negative = value < 0;
            magnitude = negative ? static_cast<std::uint64_t>(-(value + 1)) + std::uint64_t{1}
                                 : static_cast<std::uint64_t>(value);
        } else {
            magnitude = static_cast<std::uint64_t>(value);
        }
    }

    static constexpr auto from_parts(bool const is_negative, std::uint64_t const absolute_value)
        -> SignedMagnitude {
        auto result{SignedMagnitude{}};
        result.negative = is_negative && absolute_value != 0;
        result.magnitude = absolute_value;

        return result;
    }

    constexpr auto operator<=>(SignedMagnitude const& other) const noexcept {
        if (negative != other.negative) {
            return other.negative <=> negative;
        }

        return negative ? other.magnitude <=> magnitude : magnitude <=> other.magnitude;
    }

    constexpr auto operator==(SignedMagnitude const&) const -> bool = default;

    std::uint64_t magnitude{};
    bool negative{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

[[nodiscard]] auto to_string(SignedMagnitude value) -> std::string;
}
