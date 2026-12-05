#pragma once

#include <cstddef>
#include <cstdint>

namespace ioj::sim::economy_detail {
void include_neighbours_avx2(std::uint64_t* visited,
                             std::uint64_t* pending,
                             std::uint64_t const* adjacent,
                             std::size_t words);
void changed_turrets_avx2(std::uint64_t* changed,
                          std::uint64_t const* previous,
                          std::uint64_t const* current,
                          std::size_t words);
}
