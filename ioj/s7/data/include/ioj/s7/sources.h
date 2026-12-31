#pragma once

#include <ioj/file_manager.h>
#include <ioj/index_span.h>
#include <ioj/s7/ast_diagnostic.h>
#include <ioj/string_storage.h>
#include <ioj/virtual_array.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <string_view>

namespace ioj::s7 {
enum class S7FileIndex : std::uint32_t {
    Invalid = std::numeric_limits<std::uint32_t>::max(),
};

// Indices, paths and source views remain stable across insertions.
class S7Sources {
  public:
    [[nodiscard]] auto files() noexcept -> FileManager& { return files_; }
    [[nodiscard]] auto insert(FileId path, std::string_view bytes) noexcept
        -> std::expected<S7FileIndex, AstDiagnostic>;
    [[nodiscard]] auto path(S7FileIndex index) const noexcept -> std::string_view;
    [[nodiscard]] auto source(S7FileIndex index) const noexcept -> std::string_view;
    [[nodiscard]] auto size() const noexcept -> std::size_t { return paths_.size(); }
  private:
    FileManager files_;
    VirtualArray<FileId> paths_;
    VirtualArray<IndexSpan> spans_;
    StringStorage data_;
};
}
