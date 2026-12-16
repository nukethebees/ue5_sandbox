#pragma once

#include <ioj/index_span.h>
#include <ioj/s7/ast_diagnostic.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace ioj::s7 {
enum class S7FileIndex : std::uint32_t {
    Invalid = std::numeric_limits<std::uint32_t>::max(),
};

// Indices remain stable. Borrowed paths and source views expire on mutation.
class S7Sources {
  public:
    [[nodiscard]] auto insert(std::filesystem::path path, std::string_view bytes)
        -> std::expected<S7FileIndex, AstDiagnostic>;
    [[nodiscard]] auto path(S7FileIndex index) const -> std::filesystem::path const&;
    [[nodiscard]] auto source(S7FileIndex index) const -> std::string_view;
    [[nodiscard]] auto size() const -> std::size_t { return paths_.size(); }
  private:
    std::vector<std::filesystem::path> paths_;
    std::vector<IndexSpan> spans_;
    std::string data_;
};
}
