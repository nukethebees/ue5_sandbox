#pragma once

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_file_state.h>
#include <lispb/syntax/source_location.h>
#include <lispb/syntax/source_span.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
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
                               std::string_view text) -> ErrorOr<SourceFileId>;
    [[nodiscard]] auto path(SourceFileId file) const -> std::string_view;
    [[nodiscard]] auto text(SourceFileId file) const -> std::string_view;
    [[nodiscard]] auto path_id(SourceFileId file) const -> StringId;
    [[nodiscard]] auto text_id(SourceFileId file) const -> StringId;
    [[nodiscard]] auto filesystem_path(SourceFileId file) const -> std::filesystem::path;
    [[nodiscard]] auto span(SourceFileId file, std::uint32_t begin, std::uint32_t end) const
        -> SourceSpan;
    [[nodiscard]] auto location(SourceSpan span) const -> SourceLocation;
    [[nodiscard]] auto add_expansion(StringId name, SourceSpan invocation, SourceSpan definition)
        -> ExpansionId;
    [[nodiscard]] auto expansion_text(SourceSpan span) const -> std::string;
    [[nodiscard]] auto strings() const -> Strings& { return *strings_; }

    // Recheck disk-backed files on their next load; preserve unsaved document overlays.
    void refresh();
    void clear_expansions();
  private:
    Strings* strings_;

    std::vector<StringId> paths_{{}};
    std::vector<StringId> texts_{{}};
    std::vector<HandleRange> lines_{{}};
    std::vector<SourceFileState> states_{{}};
    std::vector<std::uint32_t> line_offsets_;
    std::vector<StringId> expansion_names_{{}};
    std::vector<SourceSpan> invocations_{{}};
    std::vector<SourceSpan> definitions_{{}};

    std::unordered_map<StringId, SourceFileId> loaded_files_;
};

}
