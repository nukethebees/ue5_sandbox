#include "ioj/frame_memory_resource.h"

#include "ioj/diagnostics.h"

#include <algorithm>
#include <bit>
#include <exception>
#include <format>
#include <memory>
#include <new>
#include <stdexcept>

#if defined(IOJ_WITH_TRACY)
#include <sandbox/profiling/memory.h>
#endif

namespace ioj {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
FrameMemoryResource::FrameMemoryResource(std::size_t const capacity_bytes,
                                         std::pmr::memory_resource& upstream)
    : upstream_{upstream}
    , backing_{nullptr, capacity_bytes, backing_alignment} {
    if (capacity_bytes == 0) {
        throw std::invalid_argument{"Frame memory capacity must be positive"};
    }
    backing_.data = static_cast<std::byte*>(upstream_.allocate(capacity_bytes, backing_alignment));
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

FrameMemoryResource::~FrameMemoryResource() {
    if (epoch_active_ || outstanding_allocation_count_.load(std::memory_order_relaxed) != 0) {
        std::terminate();
    }
    upstream_.deallocate(backing_.data, backing_.size_bytes, backing_.alignment);
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
auto FrameMemoryResource::do_allocate(std::size_t const bytes, std::size_t const alignment)
    -> void* {
    if (!std::has_single_bit(alignment)) {
        throw std::bad_alloc{};
    }

    auto const allocation_bytes{std::max<std::size_t>(bytes, 1)};
    auto current{claimed_bytes_.load(std::memory_order_relaxed)};
    for (;;) {
        auto* aligned_pointer{static_cast<void*>(backing_.data + current)};
        auto remaining{backing_.size_bytes - current};
        if (std::align(alignment, allocation_bytes, aligned_pointer, remaining) == nullptr) {
            auto* const allocation{upstream_.allocate(bytes, alignment)};
            record_allocation(allocation, bytes);
            return allocation;
        }

        auto* const aligned_bytes{static_cast<std::byte*>(aligned_pointer)};
        auto const aligned_offset{static_cast<std::size_t>(aligned_bytes - backing_.data)};
        auto const next{aligned_offset + allocation_bytes};
        if (claimed_bytes_.compare_exchange_weak(
                current, next, std::memory_order_relaxed, std::memory_order_relaxed)) {
            record_allocation(aligned_pointer, bytes);
            return aligned_pointer;
        }
    }
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto FrameMemoryResource::try_reclaim() noexcept -> bool {
    if (outstanding_allocation_count_.load(std::memory_order_relaxed) != 0) {
        return false;
    }

    claimed_bytes_.store(0, std::memory_order_relaxed);
    return true;
}

void FrameMemoryResource::reset() {
    if (epoch_active_) {
        fatal_error("Frame memory cannot complete a tick while a scratch epoch is active");
    }
    if (!try_reclaim()) {
        fatal_error(
            std::format("Frame memory cannot complete a tick with {} outstanding allocations",
                        outstanding_allocation_count_.load(std::memory_order_relaxed)));
    }
}

auto FrameMemoryResource::owns(void const* const pointer) const noexcept -> bool {
    auto const address{reinterpret_cast<std::uintptr_t>(pointer)};
    auto const begin{reinterpret_cast<std::uintptr_t>(backing_.data)};
    return address >= begin && address < begin + backing_.size_bytes;
}

void FrameMemoryResource::do_deallocate(void* const pointer,
                                        std::size_t const bytes,
                                        std::size_t const alignment) {
    if (!owns(pointer)) {
        upstream_.deallocate(pointer, bytes, alignment);
    }
    auto const previous{outstanding_allocation_count_.fetch_sub(1, std::memory_order_relaxed)};
    if (previous == 0) {
        std::terminate();
    }
#if defined(IOJ_WITH_TRACY)
    profiling::record_memory_free(profiling::MemoryDomain::FrameScratch, pointer);
#endif
}

auto FrameMemoryResource::do_is_equal(std::pmr::memory_resource const& other) const noexcept
    -> bool {
    return this == &other;
}

void FrameMemoryResource::record_allocation(void* const pointer, std::size_t const bytes) noexcept {
    outstanding_allocation_count_.fetch_add(1, std::memory_order_relaxed);
#if defined(IOJ_WITH_TRACY)
    profiling::record_memory_allocation(profiling::MemoryDomain::FrameScratch, pointer, bytes);
#else
    static_cast<void>(pointer);
    static_cast<void>(bytes);
#endif
}

void FrameMemoryResource::begin_epoch() {
    if (epoch_active_) {
        fatal_error("Frame scratch epochs cannot be nested");
    }
    if (outstanding_allocation_count_.load(std::memory_order_relaxed) != 0) {
        fatal_error("Frame scratch epoch started with outstanding allocations");
    }
    epoch_active_ = true;
}

void FrameMemoryResource::end_epoch() noexcept {
    if (!epoch_active_) {
        fatal_error("Frame scratch epoch ended without an active epoch");
    }
    if (!try_reclaim()) {
        fatal_error(std::format(
            "Frame scratch allocation escaped its epoch: {} allocations, {} claimed bytes",
            outstanding_allocation_count_.load(std::memory_order_relaxed),
            claimed_bytes_.load(std::memory_order_relaxed)));
    }
    epoch_active_ = false;
}

FrameScratchScope::FrameScratchScope(FrameMemoryResource& resource)
    : resource_{resource} {
    resource_.begin_epoch();
}

FrameScratchScope::~FrameScratchScope() noexcept {
    resource_.end_epoch();
}
}
