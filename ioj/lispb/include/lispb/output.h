#pragma once

#include <lispb/artifact_id.h>
#include <lispb/error_or.h>

#include <filesystem>
#include <vector>

namespace lispb {
struct Compilation;
struct PublicationOptions;

struct OutdatedArtifact {
    ArtifactId id;
    std::filesystem::path relative;
};

[[nodiscard]] auto compare_artifacts(Diagnostics& diagnostics,
                                     Compilation const& compilation,
                                     PublicationOptions const& options)
    -> ErrorOr<std::vector<OutdatedArtifact>>;

auto publish(Diagnostics& diagnostics,
             Compilation const& compilation,
             PublicationOptions const& options) -> DiagnosticId;

} // namespace lispb
