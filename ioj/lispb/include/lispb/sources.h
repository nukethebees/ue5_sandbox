#pragma once

#include <ioj/file_manager.h>
#include <ioj/index_span.h>
#include <ioj/string_encoding.h>
#include <ioj/strings.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/source_location.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <cstdint>
#include <string_view>
#include <vector>

namespace lispb {

class Sources {
  public:
    Sources(ioj::Strings& strings);

    [[nodiscard]] auto add(std::string_view path, std::string_view text) -> SourceFileId;
    [[nodiscard]] auto load(Diagnostics& diagnostics,
                            ioj::FileManager const& files,
                            ioj::FileId id,
                            std::string_view path_base) noexcept -> ErrorOr<SourceFileId>;

    [[nodiscard]] auto path(SourceFileId file, ioj::StringDecodeBuffer& buffer) const
        -> std::string_view;
    [[nodiscard]] auto text(SourceFileId file, ioj::StringDecodeBuffer& buffer) const
        -> std::string_view;
    [[nodiscard]] auto text_id(SourceFileId file) const -> StringId;
    // The returned path may borrow buffer.
    [[nodiscard]] auto location(SourceSpan span, ioj::StringDecodeBuffer& buffer) const
        -> SourceLocation;

    void clear();

  private:
    ioj::Strings& strings_;

    std::vector<StringId> paths_;
    std::vector<StringId> texts_;
    std::vector<ioj::IndexSpan> lines_;
    std::vector<std::uint32_t> line_offsets_;
};

}
