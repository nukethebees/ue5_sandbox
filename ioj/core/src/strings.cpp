#include <ioj/strings.h>

#include <ioj/index_span.h>
#include <ioj/string_encoding.h>

#include <cassert>
#include <cstddef>
#include <span>
#include <string_view>

namespace ioj {

Strings::Strings() noexcept {
    slices_.emplace_back();
    for (std::size_t i{}; i < common_string_ids::texts.size(); ++i) {
        static_cast<void>(intern(common_string_ids::texts[i]));
        assert(view_external(common_string_ids::ids[i]) == common_string_ids::texts[i]);
    }
}

auto Strings::intern(std::string_view const text) noexcept -> StringId {
    return intern(text, {});
}

auto Strings::slice(StringId const source, IndexSpan const range) noexcept -> StringId {
    StringDecodeBuffer buffer;
    auto const embedded{detail::decode_embedded(source, buffer)};
    auto const parent{embedded ? IndexSpan{} : external_span(source)};
    assert(std::size_t{range.offset} + range.count <= (embedded ? embedded->size() : parent.count));
    if (range.is_empty()) {
        return {};
    }

    if (embedded) {
        return intern({embedded->data() + range.offset, range.count});
    }

    IndexSpan const span{parent.offset + range.offset, range.count};
    return intern({bytes_.data() + span.offset, span.count}, span);
}

auto Strings::view(StringId const id, StringDecodeBuffer& buffer) const noexcept
    -> std::string_view {
    if (auto const embedded{detail::decode_embedded(id, buffer)}) {
        return *embedded;
    }

    return view_external(id);
}

auto Strings::view_external(StringId const id) const noexcept -> std::string_view {
    auto const slice{external_span(id)};
    return {bytes_.data() + slice.offset, slice.count};
}

auto Strings::external_span(StringId const id) const noexcept -> IndexSpan {
    assert(detail::is_external(id));
    return slices_[id.payload()];
}

auto Strings::append_text(std::string_view const text) noexcept -> IndexSpan {
    auto const first{bytes_.size()};
    bytes_.push_back(std::span{text});
    return IndexSpan::from_half_open(first, bytes_.size());
}

auto Strings::intern(std::string_view const text, IndexSpan source) noexcept -> StringId {
    if (auto const embedded{try_encode_embedded(text)}) {
        return *embedded;
    }

    if (auto const found{lookup_.find(text, *this)}) {
        return *found;
    }

    if (source.is_empty()) {
        source = append_text(text);
    }

    auto const index{slices_.size()};
    slices_.push_back(source);
    auto const id{detail::external_string_id(index)};
    lookup_.insert(text, id);
    return id;
}

}
