#pragma once

#include <lispb/error_or.h>

#include <filesystem>

namespace lispb {
class Project;
class Sources;
class MacroExpansions;

auto load_project(Diagnostics& diagnostics,
                  lispb::Sources& sources,
                  MacroExpansions& expansions,
                  std::filesystem::path const& path) -> ErrorOr<Project>;

} // namespace lispb
