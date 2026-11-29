#pragma once

#include <ioj/layout/analyzer/cache_capacity_analysis.hpp>
#include <ioj/layout/analyzer/cache_line_tiling.hpp>
#include <ioj/layout/memory_facts.hpp>

#include <compare>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace ioj::layout::analysis_detail {

struct MemberByteRange {
    auto operator<=>(MemberByteRange const&) const = default;

    std::uint64_t offset;
    std::uint64_t extent;
};

auto cache_capacity_analysis(std::optional<std::uint64_t> const working_set_bytes,
                             MemoryFacts const& memory) -> CacheCapacityAnalysis;

auto minimum_regions(std::uint64_t const bytes, std::uint64_t const region_bytes) -> std::uint64_t;

auto straddling_elements(std::uint64_t const element_bytes,
                         std::uint64_t const element_count,
                         std::uint64_t const region_bytes,
                         std::optional<std::uint64_t> const total_bytes)
    -> std::optional<std::uint64_t>;

auto straddling_elements_at_offset(std::uint64_t const element_bytes,
                                   std::uint64_t const element_count,
                                   std::uint64_t const region_bytes,
                                   std::optional<std::uint64_t> const total_bytes,
                                   std::uint64_t const allocation_offset)
    -> std::optional<std::uint64_t>;

auto touched_regions(std::uint64_t const stride_bytes,
                     std::span<MemberByteRange const> const members,
                     std::uint64_t const element_count,
                     std::uint64_t const region_bytes,
                     std::string& error) -> std::optional<std::uint64_t>;

auto cache_line_tiling(std::uint64_t const element_bytes, std::uint64_t const cache_line_bytes)
    -> CacheLineTiling;

}
