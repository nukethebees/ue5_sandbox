#pragma once

#include <ioj/enum_traits.h>

#include <array>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace ioj {
template <typename T, typename... Enums>
    requires (sizeof...(Enums) > 0 && (std::is_enum_v<Enums> && ...))
class EnumArray {
  public:
    static constexpr std::size_t count{(enum_count<Enums>() * ...)};

    constexpr EnumArray() = default;
    constexpr explicit EnumArray(T const& value) { elements_.fill(value); }
    constexpr explicit EnumArray(std::array<T, count> elements) noexcept(
        std::is_nothrow_move_constructible_v<std::array<T, count>>)
        : elements_{std::move(elements)} {}

    constexpr auto& operator[](this auto& self, Enums const... keys) noexcept {
        return self.elements_[index(keys...)];
    }
    auto operator==(EnumArray const&) const -> bool = default;

    constexpr void fill(T const& value) { elements_.fill(value); }
    [[nodiscard]] constexpr auto begin() noexcept { return elements_.begin(); }
    [[nodiscard]] constexpr auto begin() const noexcept { return elements_.begin(); }
    [[nodiscard]] constexpr auto end() noexcept { return elements_.end(); }
    [[nodiscard]] constexpr auto end() const noexcept { return elements_.end(); }

    [[nodiscard]] static constexpr auto size() noexcept -> std::size_t { return count; }
  private:
    template <typename... Keys, typename Factory>
    friend auto make_enum_array(Factory&& factory);

    template <typename Factory, std::size_t... Indices>
    constexpr EnumArray(Factory& factory, std::index_sequence<Indices...>)
        : elements_{(static_cast<void>(Indices), factory())...} {}

    static constexpr auto index(Enums const... keys) noexcept -> std::size_t {
        std::size_t result{};
        ((result = result * enum_count<Enums>() + static_cast<std::size_t>(keys)), ...);
        return result;
    }

    std::array<T, count> elements_{};
};

template <typename... Enums, typename Factory>
auto make_enum_array(Factory&& factory) {
    using Value = decltype(factory());
    using Array = EnumArray<Value, Enums...>;
    return Array{factory, std::make_index_sequence<Array::count>{}};
}
}
