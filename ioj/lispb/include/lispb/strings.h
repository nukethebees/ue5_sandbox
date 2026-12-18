#pragma once

#include <lispb/indices.h>
#include <lispb/string_slice.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace lispb {

class Strings {
  public:
    // Equal text, including source slices, shares one ID for the lifetime of the store.
    [[nodiscard]] auto intern(std::string_view text) -> StringId;
    [[nodiscard]] auto slice(StringId source, std::uint32_t offset, std::uint32_t length)
        -> StringId;
    // Return the empty ID when the spelling is absent.
    [[nodiscard]] auto find(std::string_view text) const -> StringId;
    // Reacquire views after interning text that grows the character buffer.
    [[nodiscard]] auto view(StringId id) const -> std::string_view;

    [[nodiscard]] auto byte_size() const -> std::size_t;
    [[nodiscard]] auto slice_count() const -> std::size_t;

  private:
    [[nodiscard]] auto slice_record(StringId id) const -> StringSlice;
    [[nodiscard]] auto append_text(std::string_view text) -> StringSlice;
    [[nodiscard]] auto intern(std::string_view text, StringSlice source) -> StringId;
    [[nodiscard]] auto find(std::size_t hash, std::string_view text) const -> StringId;

    std::string bytes_;
    std::vector<StringSlice> slices_{{}};
    std::unordered_multimap<std::size_t, StringId> interned_;
};

}
