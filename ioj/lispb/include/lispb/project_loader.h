#pragma once

#include <filesystem>

namespace lispb {
class Project;
class Sources;

auto load_project(lispb::Sources& sources, std::filesystem::path const& path) -> Project;

} // namespace lispb
