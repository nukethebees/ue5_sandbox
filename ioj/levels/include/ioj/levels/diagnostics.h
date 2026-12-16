#pragma once

#include <ioj/levels/diagnostic_code.h>

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace ioj::levels {
struct Diagnostic {
    DiagnosticCode code{};
    std::string node_path{};
    std::string message{};
    std::filesystem::path source_path{};
};
using Diagnostics = std::vector<Diagnostic>;
template <typename Result>
auto with_source_path(Result result, std::filesystem::path const& path) -> Result {
    if (!result) {
        for (auto& error : result.error()) {
            if (error.source_path.empty()) {
                error.source_path = path;
            }
        }
    }
    return result;
}

[[nodiscard]] auto format_diagnostics(Diagnostics const& diagnostics) -> std::string;
}
