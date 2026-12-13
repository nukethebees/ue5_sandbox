#pragma once

#include <array>
#include <cstdint>

namespace ioj {
template <typename T, std::uint32_t N>
    requires (N >= 2)
class MultiBuffer {
  public:
    auto current() -> T& { return buffers_[current_index_]; }
    auto current() const -> T const& { return buffers_[current_index_]; }

    auto next() -> T& { return buffers_[next_index_]; }
    auto next() const -> T const& { return buffers_[next_index_]; }

    void cycle() {
        current_index_ = next_index_;
        ++next_index_;
        if (next_index_ == N) {
            next_index_ = 0;
        }
    }

  private:
    std::array<T, N> buffers_{};
    std::uint32_t current_index_{};
    std::uint32_t next_index_{1};
};
}
