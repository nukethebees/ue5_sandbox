#pragma once

#include <filesystem>

namespace lispb {
class Project;
class Syntax;

auto load_project(lispb::Syntax& syntax, std::filesystem::path const& path) -> Project;

} // namespace lispb
