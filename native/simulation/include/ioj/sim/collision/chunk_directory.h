#pragma once

#include <ioj/diagnostics.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/collision/cell_coord.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim::collision {
struct CollisionGridStatistics {
    auto activity_since(CollisionGridStatistics const& before) const -> CollisionGridStatistics {
        auto result{*this};
        result.rebuild_count -= before.rebuild_count;
        result.static_build_count -= before.static_build_count;
        result.rebuild_nanoseconds -= before.rebuild_nanoseconds;
        result.static_build_nanoseconds -= before.static_build_nanoseconds;
        result.line_queries -= before.line_queries;
        result.line_nanoseconds -= before.line_nanoseconds;
        result.sweep_queries -= before.sweep_queries;
        result.sweep_nanoseconds -= before.sweep_nanoseconds;
        result.range_queries -= before.range_queries;
        result.range_nanoseconds -= before.range_nanoseconds;
        result.overlap_queries -= before.overlap_queries;
        result.overlap_nanoseconds -= before.overlap_nanoseconds;
        return result;
    }

    std::uint64_t chunk_side{};
    std::uint64_t logical_cells{};
    std::uint64_t directory_entries{};
    std::uint64_t dynamic_active_chunks{};
    std::uint64_t static_active_chunks{};
    std::uint64_t dynamic_allocated_chunks{};
    std::uint64_t static_allocated_chunks{};
    std::uint64_t dynamic_occupied_cells{};
    std::uint64_t static_occupied_cells{};
    std::uint64_t dynamic_memberships{};
    std::uint64_t static_memberships{};
    std::uint64_t directory_bytes{};
    std::uint64_t chunk_bytes{};
    std::uint64_t membership_bytes{};
    std::uint64_t dynamic_directory_bytes{};
    std::uint64_t static_directory_bytes{};
    std::uint64_t dynamic_chunk_bytes{};
    std::uint64_t static_chunk_bytes{};
    std::uint64_t dynamic_membership_bytes{};
    std::uint64_t static_membership_bytes{};
    std::uint64_t rebuild_count{};
    std::uint64_t static_build_count{};
    std::uint64_t rebuild_nanoseconds{};
    std::uint64_t static_build_nanoseconds{};
    std::uint64_t line_queries{};
    std::uint64_t line_nanoseconds{};
    std::uint64_t sweep_queries{};
    std::uint64_t sweep_nanoseconds{};
    std::uint64_t range_queries{};
    std::uint64_t range_nanoseconds{};
    std::uint64_t overlap_queries{};
    std::uint64_t overlap_nanoseconds{};
};

struct GridActivity {
    using Clock = std::chrono::steady_clock;
    struct Measurement {
        Measurement(GridActivity* activity, std::uint32_t count) noexcept
            : activity_{activity}
            , count_{count}
            , start_{activity ? Clock::now() : Clock::time_point{}} {}
        ~Measurement() {
            if (activity_) {
                auto const elapsed{
                    std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start_)
                        .count()};
                activity_->count.fetch_add(count_, std::memory_order_relaxed);
                activity_->nanoseconds.fetch_add(static_cast<std::uint64_t>(elapsed),
                                                 std::memory_order_relaxed);
            }
        }
        Measurement(Measurement const&) = delete;
        auto operator=(Measurement const&) -> Measurement& = delete;
      private:
        GridActivity* activity_;
        std::uint32_t count_;
        Clock::time_point start_;
    };

    std::atomic<std::uint64_t> count{};
    std::atomic<std::uint64_t> nanoseconds{};
};

// Fine cells map to packed ranges through a persistent, reusable pool of chunks.
class ChunkDirectory {
  public:
    struct Range {
        std::uint32_t offset{};
        std::uint32_t count{};
        std::uint32_t cursor{};
        std::uint32_t chunk{};
        std::uint32_t local{};
    };

    explicit ChunkDirectory(std::pmr::memory_resource& memory)
        : directory_{&memory}
        , active_{&memory}
        , chunks_{&memory}
        , ranges_{&memory} {}

    void clear() {
        for (auto const& range : ranges_) {
            chunks_[range.chunk][range.local] = absent;
        }
        for (auto const index : active_) {
            directory_[index] = absent;
        }
        active_.clear();
        ranges_.clear();
        expected_memberships_ = 0;
    }

    void configure(CollisionGridSpec const spec) {
        clear();
        auto const side{spec.chunk_side};
        if (side != side_) {
            chunks_.clear();
        }
        side_ = side;
        shift_ = std::countr_zero(side);
        mask_ = side - 1;
        chunks_x_ = levels::chunk_axis_count(spec.dimensions.x(), side);
        chunks_y_ = levels::chunk_axis_count(spec.dimensions.y(), side);
        auto const chunks_z{levels::chunk_axis_count(spec.dimensions.z(), side)};
        auto const entries{static_cast<std::size_t>(chunks_x_) * chunks_y_ * chunks_z};
        if (directory_.size() != entries) {
            // Reserve exactly the validated size rather than a growth-policy multiple.
            directory_ =
                std::pmr::vector<std::uint32_t>(entries, absent, directory_.get_allocator());
        }
    }

    auto accept_members(std::uint64_t count, std::uint32_t limit) -> bool {
        if (count > limit - expected_memberships_) {
            return false;
        }
        expected_memberships_ += count;
        return true;
    }

    void count_member(CellCoord const cell) {
        auto const directory_index{chunk_index(cell)};
        auto& chunk{directory_[directory_index]};
        if (chunk == absent) {
            chunk = static_cast<std::uint32_t>(active_.size());
            active_.push_back(directory_index);
            if (chunk == chunks_.size()) {
                chunks_.emplace_back(static_cast<std::size_t>(side_) * side_ * side_, absent);
            }
        }

        auto const local{local_index(cell)};
        auto& row{chunks_[chunk][local]};
        if (row == absent) {
            if (ranges_.size() >= absent) {
                fatal_error("Collision-grid occupied cell count exceeds uint32 capacity");
            }
            row = static_cast<std::uint32_t>(ranges_.size());
            ranges_.push_back({.chunk = chunk, .local = local});
        }
        auto& count{ranges_[row].count};
        if (count == absent) {
            fatal_error("Collision-grid per-cell membership exceeds uint32 capacity");
        }
        ++count;
    }

    auto index_members(std::uint32_t limit) -> std::uint32_t {
        std::uint64_t total{};
        for (auto& range : ranges_) {
            range.offset = static_cast<std::uint32_t>(total);
            range.cursor = range.offset;
            total += range.count;
            if (total > limit) {
                fatal_error("Collision-grid membership count exceeds storage capacity");
            }
        }
        return static_cast<std::uint32_t>(total);
    }

    auto next_destination(CellCoord const cell) -> std::uint32_t {
        auto const chunk{directory_[chunk_index(cell)]};
        auto& range{ranges_[chunks_[chunk][local_index(cell)]]};
        return range.cursor++;
    }

    auto has_chunk(CellCoord const cell) const -> bool {
        return !directory_.empty() && directory_[chunk_index(cell)] != absent;
    }

    auto range(CellCoord const cell) const -> Range const* {
        if (directory_.empty()) {
            return nullptr;
        }
        auto const chunk{directory_[chunk_index(cell)]};
        if (chunk == absent) {
            return nullptr;
        }
        auto const row{chunks_[chunk][local_index(cell)]};
        return row == absent ? nullptr : &ranges_[row];
    }

    auto active_chunks() const -> std::size_t { return active_.size(); }
    auto active_indices() const noexcept -> std::span<std::uint32_t const> { return active_; }
    auto allocated_chunks() const -> std::size_t { return chunks_.size(); }
    auto occupied_cells() const -> std::size_t { return ranges_.size(); }
    auto directory_entries() const -> std::size_t { return directory_.size(); }
    auto directory_bytes() const -> std::size_t {
        return directory_.capacity() * sizeof(std::uint32_t);
    }
    auto chunk_bytes() const -> std::size_t {
        return chunks_.size() * static_cast<std::size_t>(side_) * side_ * side_ *
                   sizeof(std::uint32_t) +
               chunks_.capacity() * sizeof(chunks_.front()) +
               active_.capacity() * sizeof(active_.front()) + ranges_.capacity() * sizeof(Range);
    }
  private:
    static constexpr std::uint32_t absent{std::numeric_limits<std::uint32_t>::max()};

    auto chunk_index(CellCoord cell) const -> std::uint32_t {
        return (static_cast<std::uint32_t>(cell.x()) >> shift_) +
               chunks_x_ * ((static_cast<std::uint32_t>(cell.y()) >> shift_) +
                            chunks_y_ * (static_cast<std::uint32_t>(cell.z()) >> shift_));
    }
    auto local_index(CellCoord cell) const -> std::uint32_t {
        return (static_cast<std::uint32_t>(cell.x()) & mask_) +
               side_ * ((static_cast<std::uint32_t>(cell.y()) & mask_) +
                        side_ * (static_cast<std::uint32_t>(cell.z()) & mask_));
    }

    std::pmr::vector<std::uint32_t> directory_;
    std::pmr::vector<std::uint32_t> active_;
    std::pmr::vector<std::pmr::vector<std::uint32_t>> chunks_;
    std::pmr::vector<Range> ranges_;
    std::uint32_t side_{};
    std::uint32_t shift_{};
    std::uint32_t mask_{};
    std::uint32_t chunks_x_{};
    std::uint32_t chunks_y_{};
    std::uint64_t expected_memberships_{};
};

template <typename Func>
void visit_cells(CellCoord min, CellCoord max, Func&& func) {
    for (auto z{min.z()}; z <= max.z(); ++z) {
        for (auto y{min.y()}; y <= max.y(); ++y) {
            for (auto x{min.x()}; x <= max.x(); ++x) {
                func(CellCoord{x, y, z});
            }
        }
    }
}
// Preserve the caller's fine-cell visit order, including when a range query fills its output.
template <std::size_t Outer, std::size_t Inner, typename Present, typename Visit>
void visit_populated_cells(
    CellCoord min, CellCoord max, std::uint32_t side, Present present, Visit visit) {
    constexpr auto middle{3 - Outer - Inner};
    auto const shift{std::countr_zero(side)};
    auto const side_int{static_cast<int>(side)};
    auto const mask{side_int - 1};
    auto const c0{min[Outer] >> shift};
    auto const c1{max[Outer] >> shift};
    auto const d0{min[middle] >> shift};
    auto const d1{max[middle] >> shift};
    auto const e0{min[Inner] >> shift};
    auto const e1{max[Inner] >> shift};
    CellCoord chunk{};
    auto const first_in_strip{[&](int d) {
        chunk[middle] = d * side_int;
        for (auto e{e0}; e <= e1; ++e) {
            chunk[Inner] = e * side_int;
            if (present(chunk)) {
                return e;
            }
        }
        return e1 + 1;
    }};
    for (auto c{c0}; c <= c1; ++c) {
        chunk[Outer] = c * side_int;
        auto first_d{d0};
        while (first_d <= d1 && first_in_strip(first_d) > e1) {
            ++first_d;
        }
        if (first_d > d1) {
            continue;
        }
        CellCoord cell{};
        auto const end_a{std::min(max[Outer], chunk[Outer] | mask)};
        for (auto a{std::max(min[Outer], chunk[Outer])}; a <= end_a; ++a) {
            cell[Outer] = a;
            for (auto d{first_d}; d <= d1; ++d) {
                auto const first_e{first_in_strip(d)};
                if (first_e > e1) {
                    continue;
                }
                auto const end_b{std::min(max[middle], chunk[middle] | mask)};
                for (auto b{std::max(min[middle], chunk[middle])}; b <= end_b; ++b) {
                    cell[middle] = b;
                    for (auto e{first_e}; e <= e1; ++e) {
                        chunk[Inner] = e * side_int;
                        if (e != first_e && !present(chunk)) {
                            continue;
                        }
                        auto const end_i{std::min(max[Inner], chunk[Inner] | mask)};
                        for (auto i{std::max(min[Inner], chunk[Inner])}; i <= end_i; ++i) {
                            cell[Inner] = i;
                            if (!visit(cell)) {
                                return;
                            }
                        }
                    }
                }
            }
        }
    }
}

}
