#pragma once

#include <lispb/language_keyword.h>

#include <filesystem>
namespace lispb {

struct RootedPath {
    lispb::LanguageKeyword base{lispb::LanguageKeyword::project_path};
    std::filesystem::path path;
};

auto resolve(RootedPath const& path,
             std::filesystem::path const& project_root,
             std::filesystem::path const& build_root) -> std::filesystem::path;

}
