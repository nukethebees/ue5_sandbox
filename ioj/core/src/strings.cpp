#include <ioj/strings.h>

#include <ioj/index_span.h>
#include <ioj/string_encoding.h>

#include <cassert>
#include <cstddef>
#include <span>
#include <string_view>

namespace ioj {

Strings::Strings() noexcept {
    slices_.resize_uninitialised(1);
    slices_.offsets()[0] = 0;
    slices_.counts()[0] = 0;

    for (std::size_t i{}; i < common_string_ids::texts.size(); ++i) {
        static_cast<void>(intern(common_string_ids::texts[i]));
        assert(view(common_string_ids::ids[i]) == common_string_ids::texts[i]);
    }
}

auto Strings::intern(std::string_view const text) noexcept -> StringId {
    return intern(text, {});
}

auto Strings::slice(StringId const source, IndexSpan const range) noexcept -> StringId {
    auto const embedded{detail::decode_embedded(source)};
    auto const index{source.payload()};
    assert(embedded || (detail::is_external(source) && index < slices_.size()));
    assert(std::size_t{range.offset} + range.count <=
           (embedded ? embedded->size() : slices_.counts()[index]));
    if (range.is_empty()) {
        return {};
    }

    if (embedded) {
        return intern({embedded->data() + range.offset, range.count});
    }

    IndexSpan const span{slices_.offsets()[index] + range.offset, range.count};
    return intern({bytes_.data() + span.offset, span.count}, span);
}

auto Strings::view(StringId const id) const noexcept -> StringView {
    if (auto const embedded{detail::decode_embedded(id)}) {
        return *embedded;
    }

    assert(detail::is_external(id));
    auto const index{id.payload()};
    assert(index < slices_.size());
    return {bytes_.data() + slices_.offsets()[index], slices_.counts()[index]};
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

    auto const index{slices_.size()};
    auto const next{detail::external_string_id(index)};
    auto const id{lookup_.find_or_insert(text, *this, next)};
    if (id != next) {
        return id;
    }

    if (source.is_empty()) {
        source = append_text(text);
    }

    slices_.resize_uninitialised(index + 1);
    slices_.offsets()[index] = source.offset;
    slices_.counts()[index] = source.count;

    return id;
}

auto Strings::intern_joined(std::initializer_list<std::string_view> strs) noexcept -> StringId {
    auto const first{bytes_.size()};
    auto last{first};

    for (auto const str : strs) {
        last += static_cast<std::uint32_t>(str.size());
    }

    if (first == last) {
        return {};
    }

    bytes_.reserve(last);
    for (auto const str : strs) {
        bytes_.unchecked_push_back(std::span{str});
    }

    auto const source{IndexSpan::from_half_open(first, last)};
    auto const next{detail::external_string_id(slices_.size())};
    auto const id{intern({bytes_.data() + first, source.count}, source)};

    if (id != next) {
        bytes_.remove_suffix(source.count);
    }

    return id;
}

}
