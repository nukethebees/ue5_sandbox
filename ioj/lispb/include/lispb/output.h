#pragma once

#include <lispb/error_or.h>
#include <lispb/text_artifact.h>

#include <cstddef>
#include <filesystem>
#include <span>
#include <vector>

namespace lispb {
struct PublicationOptions;

struct OutdatedArtifact {
    std::size_t index;
    std::filesystem::path relative;
};

[[nodiscard]] auto compare_artifacts(Diagnostics& diagnostics,
                                     std::span<TextArtifact const> artifacts,
                                     PublicationOptions const& options)
    -> ErrorOr<std::vector<OutdatedArtifact>>;

auto publish(Diagnostics& diagnostics,
             std::span<TextArtifact const> artifacts,
             PublicationOptions const& options) -> DiagnosticId;

} // namespace lispb
