#pragma once

#include <lispb/error_or.h>

#include <filesystem>

namespace lispb {
class Project;
class Sources;

auto load_project(Diagnostics& diagnostics,
                  lispb::Sources& sources,
                  std::filesystem::path const& path) -> ErrorOr<Project>;

} // namespace lispb
