#include "ioj/frame_memory_resource.h"

#include "ioj/diagnostics.h"

#include <algorithm>
#include <bit>
#include <exception>
#include <format>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>

#if defined(IOJ_WITH_TRACY)
#include <sandbox/profiling/memory.h>
#endif

namespace ioj {
struct FrameMemoryResource::Block {
    static auto header_bytes(std::size_t const alignment) -> std::size_t {
        return (sizeof(Block) + alignment - 1) & ~(alignment - 1);
    }

    std::byte* data{};
    std::size_t capacity{};
    std::size_t alignment{};
    std::atomic<std::size_t> cursor{};
    std::atomic<Block*> next{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
FrameMemoryResource::FrameMemoryResource(std::size_t const capacity_bytes,
                                         std::pmr::memory_resource& upstream)
    : upstream_{upstream} {
    if (capacity_bytes == 0) {
        throw std::invalid_argument{"Frame memory capacity must be positive"};
    }
    first_ = allocate_block(capacity_bytes, backing_alignment);
    if (!first_) {
        throw std::bad_alloc{};
    }

    active_.store(first_, std::memory_order_relaxed);
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto FrameMemoryResource::allocate_block(std::size_t const capacity, std::size_t const alignment)
    -> Block* {
    auto const block_alignment{std::max(backing_alignment, alignment)};
    auto const header_bytes{Block::header_bytes(block_alignment)};
    if (capacity > std::numeric_limits<std::size_t>::max() - header_bytes) {
        return nullptr;
    }

    auto* const storage{
        static_cast<std::byte*>(upstream_.allocate(header_bytes + capacity, block_alignment))};
    return ::new (storage) Block{storage + header_bytes, capacity, block_alignment};
}
FrameMemoryResource::~FrameMemoryResource() {
    if (epoch_active_ || outstanding_allocation_count_.load(std::memory_order_relaxed) != 0) {
        std::terminate();
    }
    for (auto* block{first_}; block;) {
        auto* const next{block->next.load(std::memory_order_relaxed)};
        auto const alignment{block->alignment};
        auto const size{Block::header_bytes(alignment) + block->capacity};
        std::destroy_at(block);
        upstream_.deallocate(block, size, alignment);
        block = next;
    }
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
    auto* block{active_.load(std::memory_order_acquire)};
    for (;;) {
        auto current{block->cursor.load(std::memory_order_relaxed)};
        for (;;) {
            auto* aligned_pointer{static_cast<void*>(block->data + current)};
            auto remaining{block->capacity - current};
            if (std::align(alignment, allocation_bytes, aligned_pointer, remaining) == nullptr) {
                break;
            }

            auto const offset{
                static_cast<std::size_t>(static_cast<std::byte*>(aligned_pointer) - block->data)};
            if (block->cursor.compare_exchange_weak(
                    current, offset + allocation_bytes, std::memory_order_relaxed)) {
                padding_bytes_.fetch_add(offset - current, std::memory_order_relaxed);
                record_allocation(aligned_pointer, bytes);
                return aligned_pointer;
            }
        }

        auto* next{block->next.load(std::memory_order_acquire)};
        if (!next) {
            std::scoped_lock lock{growth_mutex_};
            next = block->next.load(std::memory_order_relaxed);
            if (!next) {
                next = allocate_block(std::max(first_->capacity, allocation_bytes), alignment);
                if (!next) {
                    throw std::bad_alloc{};
                }

                block->next.store(next, std::memory_order_release);
            }
        }

        if (active_.compare_exchange_strong(block, next, std::memory_order_acq_rel)) {
            block = next;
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

    std::size_t claimed{};
    for (auto* block{first_}; block; block = block->next.load(std::memory_order_relaxed)) {
        claimed += block->cursor.load(std::memory_order_relaxed);
        block->cursor.store(0, std::memory_order_relaxed);
    }
    reclaimed_peak_bytes_ = std::max(reclaimed_peak_bytes_, claimed);
    active_.store(first_, std::memory_order_release);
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

    last_frame_claimed_bytes_ = reclaimed_peak_bytes_;
    last_frame_payload_bytes_ = payload_bytes_.load(std::memory_order_relaxed);
    last_frame_padding_bytes_ = padding_bytes_.load(std::memory_order_relaxed);
    last_frame_root_claim_count_ = root_claim_count_.load(std::memory_order_relaxed);

    payload_bytes_.store(0, std::memory_order_relaxed);
    padding_bytes_.store(0, std::memory_order_relaxed);
    root_claim_count_.store(0, std::memory_order_relaxed);
    reclaimed_peak_bytes_ = 0;
}

auto FrameMemoryResource::stats() const noexcept -> FrameMemoryStats {
    std::size_t claimed_bytes{};
    std::size_t capacity_bytes{};
    std::uint64_t block_count{};
    for (auto* block{first_}; block; block = block->next.load(std::memory_order_acquire)) {
        claimed_bytes += block->cursor.load(std::memory_order_relaxed);
        capacity_bytes += block->capacity;
        ++block_count;
    }
    return {
        .capacity_bytes = capacity_bytes,
        .current_claimed_bytes = claimed_bytes,
        .current_frame_peak_claimed_bytes = std::max(reclaimed_peak_bytes_, claimed_bytes),
        .current_payload_bytes = payload_bytes_.load(std::memory_order_relaxed),
        .current_padding_bytes = padding_bytes_.load(std::memory_order_relaxed),
        .current_root_claim_count = root_claim_count_.load(std::memory_order_relaxed),
        .last_frame_claimed_bytes = last_frame_claimed_bytes_,
        .last_frame_payload_bytes = last_frame_payload_bytes_,
        .last_frame_padding_bytes = last_frame_padding_bytes_,
        .last_frame_root_claim_count = last_frame_root_claim_count_,
        .outstanding_allocation_count =
            outstanding_allocation_count_.load(std::memory_order_relaxed),
        .growth_count = block_count - 1,
    };
}

auto FrameMemoryResource::owns(void const* const pointer) const noexcept -> bool {
    auto const address{reinterpret_cast<std::uintptr_t>(pointer)};
    for (auto* block{first_}; block; block = block->next.load(std::memory_order_acquire)) {
        auto const begin{reinterpret_cast<std::uintptr_t>(block->data)};
        if (address - begin < block->capacity) {
            return true;
        }
    }
    return false;
}

void FrameMemoryResource::do_deallocate(void* const pointer, std::size_t, std::size_t) {
    auto const previous{outstanding_allocation_count_.fetch_sub(1, std::memory_order_relaxed)};
    if (previous == 0) {
        std::terminate();
    }
#if defined(IOJ_WITH_TRACY)
    profiling::record_memory_free(profiling::MemoryDomain::FrameScratch, pointer);
#else
    static_cast<void>(pointer);
#endif
}

auto FrameMemoryResource::do_is_equal(std::pmr::memory_resource const& other) const noexcept
    -> bool {
    return this == &other;
}

void FrameMemoryResource::record_allocation(void* const pointer, std::size_t const bytes) noexcept {
    payload_bytes_.fetch_add(bytes, std::memory_order_relaxed);
    root_claim_count_.fetch_add(1, std::memory_order_relaxed);
    outstanding_allocation_count_.fetch_add(1, std::memory_order_relaxed);
#if defined(IOJ_WITH_TRACY)
    profiling::record_memory_allocation(profiling::MemoryDomain::FrameScratch, pointer, bytes);
#else
    static_cast<void>(pointer);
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
        auto const stats{this->stats()};
        fatal_error(std::format(
            "Frame scratch allocation escaped its epoch: {} allocations, {} claimed bytes",
            stats.outstanding_allocation_count,
            stats.current_claimed_bytes));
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
