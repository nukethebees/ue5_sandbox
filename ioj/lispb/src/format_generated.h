#pragma once

#include <lispb/error_or.h>
#include <lispb/text_artifact.h>

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace lispb::cpp::detail {

auto format_generated(Diagnostics& diagnostics,
                      std::span<TextArtifact const> files,
                      std::filesystem::path const& project_root)
    -> ErrorOr<std::vector<std::string>>;

}
