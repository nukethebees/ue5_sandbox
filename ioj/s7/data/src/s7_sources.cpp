#include <ioj/s7/sources.h>

#include <utility>

namespace ioj::s7 {
auto S7Sources::insert(FileId path, std::string_view bytes) noexcept
    -> std::expected<S7FileIndex, AstDiagnostic> {
    auto const count{paths_.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const index{static_cast<S7FileIndex>(i)};
        if (paths_[i] == path && source(index) == bytes) {
            return index;
        }
    }

    if (count == paths_.max_size() || count == spans_.max_size() ||
        bytes.size() > std::numeric_limits<std::uint32_t>::max() - data_.size()) {
        return std::unexpected{
            AstDiagnostic{AstErrorCode::LimitExceeded, "$", "S7 source storage limit exceeded."}};
    }

    paths_.push_back(path);
    spans_.push_back(
        {static_cast<std::uint32_t>(data_.size()), static_cast<std::uint32_t>(bytes.size())});
    data_.append(bytes);
    return static_cast<S7FileIndex>(count);
}

auto S7Sources::path(S7FileIndex index) const noexcept -> std::string_view {
    return files_.path(paths_[std::to_underlying(index)]);
}

auto S7Sources::source(S7FileIndex index) const -> std::string_view {
    auto const span{spans_[std::to_underlying(index)]};
    return std::string_view{data_}.substr(span.offset, span.count);
}
}
