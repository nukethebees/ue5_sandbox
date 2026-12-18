#pragma once

#include <lispb/error_or.h>
#include <lispb/handle_range.h>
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
    [[nodiscard]] auto overlay(Diagnostics& diagnostics,
                               std::filesystem::path const& path,
                               std::string_view text) -> DiagnosticId;

    [[nodiscard]] auto path(SourceFileId file) const -> std::string_view;
    [[nodiscard]] auto text(SourceFileId file) const -> std::string_view;
    [[nodiscard]] auto path_id(SourceFileId file) const -> StringId;
    [[nodiscard]] auto text_id(SourceFileId file) const -> StringId;
    [[nodiscard]] auto filesystem_path(SourceFileId file) const -> std::filesystem::path;
    [[nodiscard]] auto span(SourceFileId file, std::uint32_t begin, std::uint32_t end) const
        -> SourceSpan;
    [[nodiscard]] auto location(SourceSpan span) const -> SourceLocation;
    [[nodiscard]] auto strings() const -> Strings& { return strings_; }

    // Invalidate source file IDs and spans while preserving unsaved document overlays.
    void clear();

  private:
    struct Overlay {
        StringId path;
        StringId text;
    };

    Strings& strings_;

    std::vector<StringId> paths_{{}};
    std::vector<StringId> texts_{{}};
    std::vector<HandleRange> lines_{{}};
    std::vector<std::uint32_t> line_offsets_;

    std::vector<Overlay> overlays_;
};

}
