#include <ioj/memory/scratch_memory.h>

#include <ioj/constrained_numbers.h>
#include <ioj/require.h>

#include <limits>

namespace ioj::memory {
namespace {
auto scratch_child_count(std::uint32_t const worker_count) noexcept -> Positive<std::uint32_t> {
    require(worker_count < std::numeric_limits<std::uint32_t>::max(),
            "ScratchMemory child count overflows");
    return Positive<std::uint32_t>::make(worker_count + 1);
}
}

ScratchMemory::ScratchMemory(std::uint32_t const worker_count) noexcept
    : children_{scratch_child_count(worker_count)} {
    auto const count{worker_count + 1};
    children_.reserve(count);
    for (std::uint32_t i{}; i < count; ++i) {
        children_.unchecked_emplace_back(pages_);
    }
}

auto ScratchMemory::worker(std::uint32_t const index) noexcept -> ChunkResource& {
    require(index < children_.size() - 1, "ScratchMemory worker index out of bounds");
    return children_[index + 1];
}

void ScratchMemory::reset() noexcept {
    for (auto& child : children_) {
        child.reset();
    }
    pages_.reset();
}
}
