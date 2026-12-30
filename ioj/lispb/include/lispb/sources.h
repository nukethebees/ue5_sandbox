#pragma once

#include <ioj/file_manager.h>
#include <ioj/index_span.h>
#include <ioj/string_view.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/source_location.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <cstdint>
#include <string_view>

namespace lispb {

class Sources {
  public:
    Sources(ioj::Strings& strings);

    [[nodiscard]] auto add(std::string_view path, std::string_view text) -> SourceFileId;
    [[nodiscard]] auto load(Diagnostics& diagnostics,
                            ioj::FileManager const& files,
                            ioj::FileId id,
                            std::string_view path_base) noexcept -> ErrorOr<SourceFileId>;

    [[nodiscard]] auto path(SourceFileId file) const -> ioj::StringView;
    [[nodiscard]] auto text(SourceFileId file) const -> ioj::StringView;
    [[nodiscard]] auto text_id(SourceFileId file) const -> StringId;
    [[nodiscard]] auto location(SourceSpan span) const -> SourceLocation;

    void clear();

  private:
    ioj::Strings& strings_;

    ioj::VirtualArray<StringId> paths_;
    ioj::VirtualArray<StringId> texts_;
    ioj::VirtualArray<ioj::IndexSpan> lines_;
    ioj::VirtualArray<std::uint32_t> line_offsets_;
};

}
