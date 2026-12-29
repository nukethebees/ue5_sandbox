#pragma once

#include <cstddef>

namespace ioj::memory {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-virtual"
#endif
class MemoryResource {
  public:
    virtual ~MemoryResource() noexcept = default;

    [[nodiscard]] virtual auto allocate(std::size_t bytes, std::size_t alignment) noexcept
        -> void* = 0;
    virtual void deallocate(void* data, std::size_t bytes, std::size_t alignment) noexcept = 0;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto new_delete_resource() noexcept -> MemoryResource&;
}
