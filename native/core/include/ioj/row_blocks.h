#pragma once

#include <ioj/enum_array.h>
#include <ioj/native_soa/storage.h>

#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj {
// Block-relative rows stay valid when growth shifts later kinds.
template <typename Storage, typename Kind>
class RowBlocks {
    struct Range {
        std::uint32_t offset{};
        std::uint32_t size{};
        std::uint32_t capacity{};
    };

  public:
    explicit RowBlocks(std::pmr::memory_resource& memory)
        : storage_{memory} {}

    auto view(Kind kind) {
        auto const range{ranges_[kind]};
        return storage_.view(range.offset, range.size);
    }
    auto const_view(Kind kind) const {
        auto const range{ranges_[kind]};
        return storage_.const_view(range.offset, range.size);
    }

    auto append(Kind kind, std::uint32_t count) {
        auto& range{ranges_[kind]};
        auto const first{range.size};
        auto const required{first + count};
        if (required > range.capacity) {
            grow(kind, required);
        }
        range.size = required;
        return storage_.view(range.offset + first, count);
    }

    void remove_at_swap(Kind kind, std::span<std::uint32_t const> rows) {
        auto& range{ranges_[kind]};
        auto const data{storage_.const_view()};
        soa_storage_detail::for_each_removal_run(
            range.size, rows, [&](auto dest, auto source, auto count) {
                storage_.copy_elements(range.offset + dest, data, range.offset + source, count);
            });
        range.size -= static_cast<std::uint32_t>(rows.size());
    }

  private:
    void grow(Kind kind, std::uint32_t required) {
        auto& range{ranges_[kind]};
        auto const capacity{
            native_soa::growth_capacity(required, range.capacity, Storage::capacity_block_bound)};
        auto const extra{capacity - range.capacity};
        auto const tail{range.offset + range.capacity};
        auto const length{storage_.num() - tail};
        storage_.add_uninitialised(extra);
        storage_.copy_elements(tail + extra, storage_.const_view(), tail, length);
        range.capacity = capacity;
        for (auto& later : ranges_) {
            if (&later > &range) {
                later.offset += extra;
            }
        }
    }

    Storage storage_;
    EnumArray<Range, Kind> ranges_;
};
}
