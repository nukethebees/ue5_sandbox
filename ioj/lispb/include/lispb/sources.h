#pragma once

#include <ioj/index_span.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/source_location.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>
namespace lispb {
class Strings;
class Diagnostics;
}

namespace lispb {

class Sources {
  public:
    Sources(Strings& strings);

    [[nodiscard]] auto add(std::string_view path, std::string_view text) -> SourceFileId;
    [[nodiscard]] auto load(Diagnostics& diagnostics,
                            std::filesystem::path const& path,
                            std::string_view display_path = {}) -> ErrorOr<SourceFileId>;

    [[nodiscard]] auto path(SourceFileId file) const -> std::string_view;
    [[nodiscard]] auto text(SourceFileId file) const -> std::string_view;
    [[nodiscard]] auto text_id(SourceFileId file) const -> StringId;
    [[nodiscard]] auto location(SourceSpan span) const -> SourceLocation;

    void clear();

  private:
    Strings& strings_;

    std::vector<StringId> paths_;
    std::vector<StringId> texts_;
    std::vector<ioj::IndexSpan> lines_;
    std::vector<std::uint32_t> line_offsets_;
};

}
