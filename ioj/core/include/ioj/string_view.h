#pragma once

#include <ioj/require.h>

#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <string_view>
#include <type_traits>

namespace ioj {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union-declaration"
#pragma clang diagnostic ignored "-Wioj-union-access"
#pragma clang diagnostic ignored "-Wioj-union"
#endif
class StringView {
    static constexpr std::uint32_t inline_capacity{8};

  public:
    constexpr StringView() noexcept = default;

    constexpr StringView(char const* bytes, std::uint32_t length) noexcept
        : size_{length} {
        if (length > inline_capacity) {
            external_ = bytes;
            return;
        }

        for (std::uint32_t i{}; i < length; ++i) {
            embedded_[i] = bytes[i];
        }
    }

    explicit StringView(std::string_view text) noexcept
        : StringView{text.data(), checked_size(text.size())} {}

    [[nodiscard]] constexpr auto operator[](std::size_t index) const noexcept -> char {
        return data()[index];
    }

    [[nodiscard]] constexpr auto operator==(StringView const& other) const noexcept -> bool {
        return as_view() == other.as_view();
    }

    [[nodiscard]] constexpr auto operator==(std::string_view other) const noexcept -> bool {
        return as_view() == other;
    }

    [[nodiscard]] constexpr auto size() const noexcept -> std::uint32_t { return size_; }
    [[nodiscard]] constexpr auto empty() const noexcept -> bool { return size_ == 0; }

    [[nodiscard]] constexpr auto data() const& noexcept -> char const* {
        return size_ <= inline_capacity ? embedded_ : external_;
    }
    auto data() const&& -> char const* = delete;

    [[nodiscard]] constexpr auto begin() const& noexcept -> char const* { return data(); }
    auto begin() const&& -> char const* = delete;

    [[nodiscard]] constexpr auto end() const& noexcept -> char const* { return data() + size_; }
    auto end() const&& -> char const* = delete;

    [[nodiscard]] constexpr auto as_view() const& noexcept -> std::string_view {
        return {data(), size_};
    }
    auto as_view() const&& -> std::string_view = delete;

    [[nodiscard]] constexpr operator std::string_view(this StringView const& self) noexcept {
        return self.as_view();
    }
    operator std::string_view(this StringView const&&) = delete;

  private:
    [[nodiscard]] static auto checked_size(std::size_t length) noexcept -> std::uint32_t {
        require(length <= std::numeric_limits<std::uint32_t>::max(), "StringView length overflow");
        return static_cast<std::uint32_t>(length);
    }

    union {
        char embedded_[inline_capacity]{};
        char const* external_;
    };
    std::uint32_t size_{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

static_assert(sizeof(StringView) == 16);
static_assert(std::is_trivially_copyable_v<StringView>);
static_assert(std::is_trivially_destructible_v<StringView>);
} // namespace ioj

template <>
struct std::formatter<ioj::StringView> : std::formatter<std::string_view> {
    template <typename FormatContext>
    auto format(ioj::StringView const& value, FormatContext& context) const ->
        typename FormatContext::iterator {
        return std::formatter<std::string_view>::format(value.as_view(), context);
    }
};
