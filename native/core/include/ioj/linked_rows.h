#pragma once
#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <utility>
#include <vector>

namespace ioj {
template <typename Entry>
struct IndexedRows {
    explicit IndexedRows(std::pmr::memory_resource& memory)
        : rows{&memory} {}
    auto append(std::uint32_t slot) -> Entry& {
        assert(slot == rows.size());
        rows.emplace_back();
        return rows[slot];
    }
    std::pmr::vector<Entry> rows;
};

template <typename Key, typename Storage>
struct DenseRows {
    explicit DenseRows(std::pmr::memory_resource& memory)
        : values{memory}
        , keys{&memory} {}
    auto append(Key id) -> std::uint32_t {
        auto const index{values.num()};
        values.add_defaulted(1);
        keys.push_back(id);
        return index;
    }

    // Repair the moved key before processing another removal from the same batch.
    void erase(std::uint32_t row, auto repair) {
        values.remove_at_swap(row, 1);
        if (row < values.num()) {
            keys[row] = keys.back();
            repair(keys[row], row);
        }
        keys.pop_back();
    }

    Storage values;
    std::pmr::vector<Key> keys;
};
}
