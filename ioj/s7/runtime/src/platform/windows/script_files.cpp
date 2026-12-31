#include "../../script_files.h"

#include <ioj/ascii.h>
#include <ioj/require.h>

namespace ioj::s7::detail {
void require_script_path(std::string_view requested_path) noexcept {
    require(!(requested_path.empty() || requested_path.front() == '/' ||
              requested_path.front() == '\\' || requested_path.contains(':') ||
              requested_path.contains('\0')),
            "import requires a relative .scm path.");
    std::size_t component_start{};
    auto const path_size{requested_path.size()};
    for (std::size_t index{}; index <= path_size; ++index) {
        if (index != path_size && requested_path[index] != '/' && requested_path[index] != '\\') {
            continue;
        }

        auto const component{requested_path.substr(component_start, index - component_start)};
        require(!(component.empty() || component == "." || component == ".."),
                "import paths cannot contain '.' or '..'.");
        component_start = index + 1;
    }
    require(!(path_size < 4 || !equals_ignore_case(requested_path.substr(path_size - 4), ".scm")),
            "import only accepts .scm files.");
}

auto within_root(std::string_view root, std::string_view candidate) noexcept -> bool {
    return !root.empty() && candidate.size() > root.size() &&
           equals_ignore_case(candidate.substr(0, root.size()), root) &&
           (root.ends_with('\\') || candidate[root.size()] == '\\');
}
}
