#include <ioj/vulkan.h>

#include <ioj/diagnostics.h>

#include <vulkan/vk_enum_string_helper.h>

#include <cstdio>

namespace ioj::detail {
[[noreturn]] void vk_require_failed(VkResult const result,
                                    std::string_view const message,
                                    std::source_location const location) noexcept {
    std::fprintf(stderr,
                 "%s:%u: %s: %s: ",
                 location.file_name(),
                 static_cast<unsigned>(location.line()),
                 location.function_name(),
                 string_VkResult(result));
    fatal_error(message);
}
} // namespace ioj::detail
