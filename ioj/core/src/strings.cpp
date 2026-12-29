#include <ioj/strings.h>

#include <ioj/index_span.h>
#include <ioj/string_id.h>

#include <cassert>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <string_view>

namespace ioj {

auto Strings::intern(std::string_view const text) -> StringId {
    return intern(text, {});
}

auto Strings::slice(StringId const source, IndexSpan const range) -> StringId {
    auto const parent{slice_record(source)};
    assert(range.offset <= parent.count && range.count <= parent.count - range.offset);

    return intern(view(source).substr(range.offset, range.count),
                  {parent.offset + range.offset, range.count});
}

auto Strings::view(StringId const id) const -> std::string_view {
    auto const slice{slice_record(id)};
    if (slice.is_empty()) {
        return {};
    }

    return {bytes_.data() + slice.offset, slice.count};
}

auto Strings::slice_record(StringId const id) const -> IndexSpan {
    assert(id.value < slices_.size());
    return slices_[id.value];
}

auto Strings::append_text(std::string_view const text) -> IndexSpan {
    auto const first{bytes_.size()};
    bytes_.push_back(std::span{text});
    return IndexSpan::from_half_open(first, bytes_.size());
}

auto Strings::intern(std::string_view const text, IndexSpan source) -> StringId {
    if (text.empty()) {
        return {};
    }

    auto const hash{std::hash<std::string_view>{}(text)};
    auto const [begin, end]{interned_.equal_range(hash)};
    for (auto current{begin}; current != end; ++current) {
        if (view(current->second) == text) {
            return current->second;
        }
    }

    if (source.is_empty()) {
        source = append_text(text);
    }

    assert(slices_.size() < std::numeric_limits<std::uint32_t>::max());
    auto const id{StringId{static_cast<std::uint32_t>(slices_.size())}};
    slices_.push_back(source);
    interned_.emplace(hash, id);
    return id;
}

}
