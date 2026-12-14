#include <lispb/rooted_path.h>

#include <lispb/language_keyword.h>

#include <filesystem>

namespace lispb {
auto resolve(RootedPath const& path,
             std::filesystem::path const& project_root,
             std::filesystem::path const& build_root) -> std::filesystem::path {
    return ((path.base == lispb::LanguageKeyword::project_path ? project_root : build_root) /
            path.path)
        .lexically_normal();
}

} // namespace lispb
