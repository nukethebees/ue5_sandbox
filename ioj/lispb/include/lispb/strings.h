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
    // Reacquire views after interning text that grows the character buffer.
    [[nodiscard]] auto view(StringId id) const -> std::string_view;

  private:
    [[nodiscard]] auto slice_record(StringId id) const -> StringSlice;
    [[nodiscard]] auto append_text(std::string_view text) -> StringSlice;
    [[nodiscard]] auto intern(std::string_view text, StringSlice source) -> StringId;

    std::string bytes_;
    std::vector<StringSlice> slices_{{}};
    std::unordered_multimap<std::size_t, StringId> interned_;
};

}
