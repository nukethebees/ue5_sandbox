#include <sbx/memory_resource.h>

#include "sbx_mimalloc_prefix.h"

#if defined(IOJ_WITH_TRACY)
#include <sandbox/profiling/memory.h>
#endif

#include <mimalloc.h>

#include <cstddef>
#include <memory_resource>
#include <new>

namespace sbx::memory {

class MimallocResource final : public std::pmr::memory_resource {
    auto do_allocate(std::size_t const bytes, std::size_t const alignment) -> void* override {
        auto* const allocation{mi_malloc_aligned(bytes, alignment)};
        if (allocation == nullptr) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
            throw std::bad_alloc{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        }

#if defined(IOJ_WITH_TRACY)
        ioj::profiling::record_memory_allocation(
            ioj::profiling::MemoryDomain::Mimalloc, allocation, bytes);
#endif
        return allocation;
    }

    void do_deallocate(void* const data, std::size_t, std::size_t) override {
#if defined(IOJ_WITH_TRACY)
        ioj::profiling::record_memory_free(ioj::profiling::MemoryDomain::Mimalloc, data);
#endif
        mi_free(data);
    }

    auto do_is_equal(std::pmr::memory_resource const& other) const noexcept -> bool override {
        return this == &other;
    }
};

auto mimalloc_resource() noexcept -> std::pmr::memory_resource* {
    static MimallocResource resource;
    return &resource;
}

}
