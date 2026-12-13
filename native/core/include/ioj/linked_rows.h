#pragma once

#include <ioj/diagnostics.h>
#include <ioj/row_blocks.h>
#include <ioj/single_allocation/removal.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <memory_resource>
#include <span>
#include <utility>
#include <vector>

namespace ioj {
template <typename Key, auto Category, auto Slot>
struct RowLinks {
    using Kind = decltype((Key{}.*Category)());

    template <typename Row>
    struct Column {
        Kind kind;
        std::span<Row> rows;
    };

    static auto insert(std::span<Key const> ids, Kind kind, auto& lookup) -> std::uint32_t {
        assert(std::in_range<std::uint32_t>(ids.size()));
        auto const count{static_cast<std::uint32_t>(ids.size())};

        auto const first{lookup.num()};
        assert(std::in_range<std::uint32_t>(ids.size() + first));
        for (std::uint32_t i{}; i < count; ++i) {
            if ((ids[i].*Category)() != kind || (ids[i].*Slot)() != first + i) {
                fatal_error("Linked rows require consecutive slots of the declared kind");
            }
        }

        lookup.add_defaulted(count);
        return count;
    }

    static auto append(auto& table, std::uint32_t count) {
        auto const first{table.num()};
        table.add_defaulted(count);
        return table.view(first, count);
    }

    template <typename Row>
    static void link(std::span<Key const> ids, std::span<Row> column, std::span<Key> reverse) {
        assert(reverse.size() <= Row::index_layout.value_mask + 1ULL);
        auto const first{static_cast<std::uint32_t>(reverse.size() - ids.size())};
        auto const slots{column.last(ids.size())};
        if (!ids.empty() && ids.data() != reverse.data() + first) {
            std::ranges::copy(ids, reverse.begin() + first);
        }
        auto const count{ids.size()};
        for (std::uint32_t i{}; i < count; ++i) {
            slots[i] = Row{first + i};
        }
    }

    static void index_keys(std::span<Key const> ids, std::span<Key> keys) {
        std::ranges::copy(ids, keys.last(ids.size()).begin());
    }

    static void retire_keys(std::span<Key const> ids, Kind kind, std::span<Key> keys) {
        for (auto id : ids) {
            auto& key{keys[(id.*Slot)()]};
            if ((id.*Category)() != kind || key != id) {
                fatal_error("Invalid indexed key retirement");
            }
            key = {};
        }
    }

    template <typename Row>
    static void compact(auto& table,
                        std::span<Key const> keys,
                        std::span<std::uint32_t const> rows,
                        std::initializer_list<Column<Row>> columns) {
        soa_storage_detail::for_each_removal_run(
            table.num(), rows, [&](auto destination, auto source, auto count) {
                auto const end{source + count};
                while (source < end) {
                    auto const kind{(keys[source].*Category)()};
                    auto const column{std::ranges::find(columns, kind, &Column<Row>::kind)};
                    assert(column != columns.end());
                    do {
                        auto& row{column->rows[(keys[source].*Slot)()]};
                        if (row.is_valid()) {
                            assert(row.index() == source);
                            row = Row{destination};
                        }
                        ++source;
                        ++destination;
                    } while (source < end && (keys[source].*Category)() == kind);
                }
            });
        table.remove_at_swap(rows);
    }

    template <typename Row>
    static void retire(auto& table,
                       std::span<Key const> keys,
                       std::span<std::uint32_t const> rows,
                       Kind kind,
                       std::span<Row> column,
                       std::initializer_list<Column<Row>> columns) {
        for (auto row : rows) {
            if (row >= keys.size() || (keys[row].*Category)() != kind) {
                fatal_error("Invalid primary row retirement");
            }
            auto& current{column[(keys[row].*Slot)()]};
            assert(!current.is_valid() || current.index() == row);
            current = {};
        }
        compact<Row>(table, keys, rows, columns);
    }

    template <typename Row>
    static auto unlink(std::span<Key const> keys,
                       std::span<Key const> primary,
                       std::span<std::uint32_t const> rows,
                       std::span<Row> column,
                       std::pmr::memory_resource& scratch) {
        std::pmr::vector<std::uint32_t> indices{&scratch};
        indices.reserve(rows.size());
        for (auto row : rows) {
            auto& current{column[(primary[row].*Slot)()]};
            if (!current.is_valid() || keys[current.index()] != primary[row]) {
                fatal_error("Linked row does not match retiring key");
            }
            indices.push_back(current.index());
            current = {};
        }
        std::ranges::sort(indices, std::ranges::greater{});
        return indices;
    }

    template <typename Row>
    static void retire_linked(auto& table,
                              std::span<Key const> keys,
                              std::span<Key const> primary,
                              std::span<std::uint32_t const> rows,
                              std::span<Row> column,
                              std::initializer_list<Column<Row>> columns,
                              std::pmr::memory_resource& scratch) {
        auto const indices{unlink(keys, primary, rows, column, scratch)};
        compact<Row>(table, keys, indices, columns);
    }

    template <typename Row>
    static void retire_block(auto& table,
                             Kind kind,
                             std::span<Key const> keys,
                             std::span<Key const> primary,
                             std::span<std::uint32_t const> rows,
                             std::span<Row> column,
                             std::pmr::memory_resource& scratch) {
        auto const indices{unlink(keys, primary, rows, column, scratch)};
        soa_storage_detail::for_each_removal_run(static_cast<std::uint32_t>(keys.size()),
                                                 indices,
                                                 [&](auto destination, auto source, auto count) {
                                                     for (std::uint32_t i{}; i < count; ++i) {
                                                         column[(keys[source + i].*Slot)()] =
                                                             Row{destination + i};
                                                     }
                                                 });
        table.remove_at_swap(kind, indices);
    }
};
}
