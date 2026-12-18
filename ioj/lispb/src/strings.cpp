#include <lispb/strings.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string_view>

namespace lispb {

auto Strings::intern(std::string_view const text) -> StringId {
    return intern(text, {});
}

auto Strings::slice(StringId const source, std::uint32_t const offset, std::uint32_t const length)
    -> StringId {
    auto const parent{slice_record(source)};
    assert(offset <= parent.length && length <= parent.length - offset);

    return intern(view(source).substr(offset, length), {parent.offset + offset, length});
}

auto Strings::find(std::string_view const text) const -> StringId {
    return find(std::hash<std::string_view>{}(text), text);
}

auto Strings::view(StringId const id) const -> std::string_view {
    auto const slice{slice_record(id)};
    return std::string_view{bytes_}.substr(slice.offset, slice.length);
}

auto Strings::byte_size() const -> std::size_t {
    return bytes_.size();
}

auto Strings::slice_count() const -> std::size_t {
    return slices_.size();
}

auto Strings::slice_record(StringId const id) const -> StringSlice {
    assert(id.value < slices_.size());
    return slices_[id.value];
}

auto Strings::append_text(std::string_view const text) -> StringSlice {
    assert(text.size() <= std::numeric_limits<std::uint32_t>::max() - bytes_.size());

    auto const offset{static_cast<std::uint32_t>(bytes_.size())};
    auto const length{static_cast<std::uint32_t>(text.size())};
    bytes_.append(text);

    return {offset, length};
}

auto Strings::intern(std::string_view const text, StringSlice source) -> StringId {
    if (text.empty()) {
        return {};
    }

    auto const hash{std::hash<std::string_view>{}(text)};
    if (auto const found{find(hash, text)}; found.value != 0) {
        return found;
    }

    if (source.length == 0) {
        source = append_text(text);
    }

    assert(slices_.size() < std::numeric_limits<std::uint32_t>::max());
    auto const id{StringId{static_cast<std::uint32_t>(slices_.size())}};
    slices_.push_back(source);
    interned_.emplace(hash, id);
    return id;
}

auto Strings::find(std::size_t const hash, std::string_view const text) const -> StringId {
    auto const [begin, end]{interned_.equal_range(hash)};

    for (auto current{begin}; current != end; ++current) {
        if (view(current->second) == text) {
            return current->second;
        }
    }

    return {};
}

}
