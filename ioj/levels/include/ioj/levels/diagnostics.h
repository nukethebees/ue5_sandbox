#pragma once

#include <ioj/index_span.h>
#include <ioj/levels/diagnostic_code.h>
#include <ioj/string_storage.h>
#include <ioj/virtual_array.h>

#include <expected>
#include <string>
#include <string_view>

namespace ioj::levels {
struct Diagnostic {
    DiagnosticCode code{};
    IndexSpan node_path{};
    IndexSpan message{};
    IndexSpan source_path{};
};

struct Diagnostics {
    void add(DiagnosticCode code, std::string_view node_path, std::string_view message) noexcept {
        errors.push_back({code, strings.append(node_path), strings.append(message), {}});
    }

    StringStorage strings;
    VirtualArray<Diagnostic> errors;
};

void attach_source_path(Diagnostics& diagnostics, std::string_view path) noexcept;

template <typename Result>
auto with_source_path(Result result, std::string_view path) noexcept -> Result {
    if (!result) {
        attach_source_path(result.error(), path);
    }

    return result;
}

[[nodiscard]] auto format_diagnostics(Diagnostics const& diagnostics) -> std::string;
}
