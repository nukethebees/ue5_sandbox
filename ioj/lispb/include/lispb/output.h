#pragma once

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

[[nodiscard]] auto compare_artifacts(Compilation const& compilation,
                                     PublicationOptions const& options) -> ArtifactComparison;
void publish(Compilation const& compilation, PublicationOptions const& options);

} // namespace lispb
