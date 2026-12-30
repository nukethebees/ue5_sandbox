#include <ioj/levels/diagnostics.h>

#include <ioj/files.h>

#include <format>
#include <iterator>

namespace ioj::levels {
void attach_source_path(Diagnostics& diagnostics, std::filesystem::path const& path) {
    if (path.empty()) {
        return;
    }

    IndexSpan source_path{};
    for (auto& error : diagnostics.errors) {
        if (!error.source_path.is_empty()) {
            continue;
        }

        if (source_path.is_empty()) {
            source_path = diagnostics.strings.append(ioj::path_to_utf8(path));
        }

        error.source_path = source_path;
    }
}

auto format_diagnostics(Diagnostics const& diagnostics) -> std::string {
    std::string result;
    for (auto const& diagnostic : diagnostics.errors) {
        if (!result.empty()) {
            result += '\n';
        }

        auto const source_path{diagnostics.strings.view(diagnostic.source_path)};
        if (!source_path.empty()) {
            std::format_to(std::back_inserter(result), "{}: ", source_path);
        }

        std::format_to(std::back_inserter(result),
                       "{}: {}",
                       diagnostics.strings.view(diagnostic.node_path),
                       diagnostics.strings.view(diagnostic.message));
    }

    return result;
}
}
