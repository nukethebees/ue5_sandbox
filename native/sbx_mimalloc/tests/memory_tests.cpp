#include <sbx/memory_resource.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory_resource>
#include <new>

auto main() -> int {
    auto* const resource{sbx::memory::mimalloc_resource()};
    if (resource != sbx::memory::mimalloc_resource() || !resource->is_equal(*resource) ||
        resource->is_equal(*std::pmr::new_delete_resource())) {
        return 1;
    }

    for (auto const alignment : {std::size_t{1}, std::size_t{64}, std::size_t{256}}) {
        auto* const allocation{resource->allocate(1024, alignment)};
        auto const valid{reinterpret_cast<std::uintptr_t>(allocation) % alignment == 0};
        resource->deallocate(allocation, 1024, alignment);
        if (!valid) {
            return 1;
        }
    }

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        auto* const allocation{resource->allocate(std::numeric_limits<std::size_t>::max(), 64)};
        resource->deallocate(allocation, std::numeric_limits<std::size_t>::max(), 64);
    } catch (std::bad_alloc const&) {
        return 0;
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    return 1;
}
