#pragma once

#include <lispb/error_or.h>

#include <filesystem>
#include <vector>

namespace lispb {
struct Compilation;
struct PublicationOptions;

enum class ArtifactStatus { current, stale };

struct ArtifactComparison {
    ArtifactStatus status;
    std::vector<std::filesystem::path> outdated_paths;
};

[[nodiscard]] auto compare_artifacts(Diagnostics& diagnostics,
                                     Compilation const& compilation,
                                     PublicationOptions const& options)
    -> ErrorOr<ArtifactComparison>;
auto publish(Diagnostics& diagnostics,
             Compilation const& compilation,
             PublicationOptions const& options) -> DiagnosticId;

} // namespace lispb
