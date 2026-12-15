#pragma once

#include <ioj/host/message_storage.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <memory_resource>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ioj::host {
// The sender builds descriptors after enqueueing finishes. Payloads stay in its outbox.
class MessageViews {
  public:
    explicit MessageViews(std::pmr::memory_resource& upstream)
        : memory_{local_.data(), local_.size(), &upstream} {}

    void clear() { memory_.release(); }

    template <typename T, typename Allocator>
    auto column(std::vector<T, Allocator> const& values) {
        if constexpr (requires(T const& value) { element(value); }) {
            using View = decltype(element(values.front()));
            static_assert(std::is_trivially_destructible_v<View>);
            if (values.empty()) {
                return std::span<View const>{};
            }

            auto* const first{
                std::pmr::polymorphic_allocator<View>{&memory_}.allocate(values.size())};
            auto* next{first};
            for (auto const& value : values) {
                std::construct_at(next++, element(value));
            }
            return std::span<View const>{first, values.size()};
        } else {
            static_assert(std::is_trivially_copyable_v<T>, "Provide a read-only payload view");
            return std::span<T const>{values};
        }
    }

  private:
    static auto element(std::string const& text) -> std::string_view { return text; }
    static auto element(SettingsApplied const& result) -> SettingsAppliedView {
        return {result.operation, result.error};
    }
    alignas(std::max_align_t) std::array<std::byte, 1024> local_;
    std::pmr::monotonic_buffer_resource memory_;
};
}
