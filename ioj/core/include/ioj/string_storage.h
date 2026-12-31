#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <cassert>
#include <cstdint>
#include <span>
#include <string_view>

namespace ioj {

// Ranges belong to this storage. Views survive appends while the backing bytes live.
class StringStorage {
  public:
    [[nodiscard]] auto size() const noexcept -> std::uint32_t { return bytes_.size(); }
    [[nodiscard]] auto max_size() const noexcept -> std::uint32_t { return bytes_.max_size(); }

    [[nodiscard]] auto append(std::string_view const text) noexcept -> IndexSpan {
        if (text.empty()) {
            return {};
        }

        auto const first{bytes_.size()};
        bytes_.push_back(std::span{text});
        return IndexSpan::from_half_open(first, bytes_.size());
    }

    [[nodiscard]] auto append_terminated(std::string_view const text) noexcept -> IndexSpan {
        auto const first{bytes_.size()};
        bytes_.push_back(std::span{text});
        auto const range{IndexSpan::from_half_open(first, bytes_.size())};
        bytes_.push_back('\0');
        return range;
    }

    [[nodiscard]] auto view(IndexSpan const range) const noexcept -> std::string_view {
        if (range.is_empty()) {
            return {};
        }

        assert(range.offset <= bytes_.size());
        assert(range.count <= bytes_.size() - range.offset);
        return {bytes_.data() + range.offset, range.count};
    }

    // The range must refer to terminated text in this storage.
    [[nodiscard]] auto c_str(IndexSpan const range) const noexcept -> char const* {
        assert(range.offset < bytes_.size());
        assert(range.count < bytes_.size() - range.offset);
        assert(bytes_[range.end()] == '\0');
        return bytes_.data() + range.offset;
    }

  private:
    VirtualArray<char> bytes_;
};
}
