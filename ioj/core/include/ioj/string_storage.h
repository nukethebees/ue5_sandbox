#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <cassert>
#include <cstdint>
#include <span>
#include <string_view>

namespace ioj {

// Views survive appends. Truncation invalidates ranges that extend past the new size.
class StringStorage {
  public:
    using value_type = char;

    StringStorage() noexcept = default;
    explicit StringStorage(Positive<std::uint32_t> capacity) noexcept
        : bytes_{capacity} {}

    auto operator+=(std::string_view text) noexcept -> StringStorage& {
        bytes_.push_back(std::span{text});
        return *this;
    }

    auto operator+=(char value) noexcept -> StringStorage& {
        push_back(value);
        return *this;
    }

    [[nodiscard]] auto size() const noexcept -> std::uint32_t { return bytes_.size(); }
    [[nodiscard]] auto max_size() const noexcept -> std::uint32_t { return bytes_.max_size(); }
    [[nodiscard]] auto back() const noexcept -> char { return bytes_[size() - 1]; }

    void push_back(char value) noexcept { bytes_.push_back(value); }

    void truncate(std::uint32_t length) noexcept {
        assert(length <= size());
        bytes_.remove_suffix(size() - length);
    }

    [[nodiscard]] auto append(std::string_view const text) noexcept -> IndexSpan {
        if (text.empty()) {
            return {};
        }

        auto const first{bytes_.size()};
        *this += text;
        return IndexSpan::from_half_open(first, bytes_.size());
    }

    [[nodiscard]] auto append_terminated(std::string_view const text) noexcept -> IndexSpan {
        auto const first{bytes_.size()};
        *this += text;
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
