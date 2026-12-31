#include <ioj/require.h>
#include <ioj/s7/sources.h>

#include <utility>

namespace ioj::s7 {
auto S7Sources::insert(FileId path, std::string_view bytes) noexcept -> S7FileIndex {
    auto const count{paths_.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const index{static_cast<S7FileIndex>(i)};
        if (paths_[i] == path && source(index) == bytes) {
            return index;
        }
    }

    require(count < paths_.max_size() && count < spans_.max_size() &&
                bytes.size() <= data_.max_size() - data_.size(),
            "S7 source storage limit exceeded");

    paths_.push_back(path);
    spans_.push_back(data_.append(bytes));
    return static_cast<S7FileIndex>(count);
}

auto S7Sources::path(S7FileIndex index) const noexcept -> std::string_view {
    require(std::to_underlying(index) < size(), "Invalid S7 source index");
    return files_.path(paths_[std::to_underlying(index)]);
}

auto S7Sources::source(S7FileIndex index) const noexcept -> std::string_view {
    require(std::to_underlying(index) < size(), "Invalid S7 source index");
    return data_.view(spans_[std::to_underlying(index)]);
}
}
