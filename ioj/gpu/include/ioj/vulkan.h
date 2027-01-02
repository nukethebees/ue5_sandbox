#pragma once

#include <vulkan/vulkan_core.h>

#include <source_location>
#include <string_view>

namespace ioj {
namespace detail {
[[noreturn]] void vk_require_failed(VkResult result,
                                    std::string_view message,
                                    std::source_location location) noexcept;
}

constexpr void
    vk_require(VkResult const result,
               std::string_view const message,
               std::source_location const location = std::source_location::current()) noexcept {
    if (result != VK_SUCCESS) [[unlikely]] {
        detail::vk_require_failed(result, message, location);
    }
}
}
