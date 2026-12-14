#pragma once

#include <lispb/artifact_id.h>

#include <filesystem>
#include <string>
#include <vector>
namespace lispb {

struct Compilation {
    std::vector<ArtifactId> artifacts;
    std::vector<std::string> owners;
    std::vector<std::filesystem::path> dependencies;

    void add_text(std::filesystem::path path, std::string content);

    auto path(ArtifactId id) const -> std::filesystem::path const&;

    auto text(ArtifactId id) const -> std::string const&;


  private:
    std::vector<std::filesystem::path> text_paths_;
    std::vector<std::string> text_contents_;
};

}
