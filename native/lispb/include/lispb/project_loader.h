#pragma once

#include <lispb/syntax/indices.h>

#include <filesystem>

namespace lispb {
class Project;
class Syntax;

auto load_project(lispb::Syntax& syntax, std::filesystem::path const& path) -> Project;
auto parse_project(lispb::Syntax& syntax,
                   lispb::SourceFileId file,
                   std::filesystem::path const& path) -> Project;

} // namespace lispb
