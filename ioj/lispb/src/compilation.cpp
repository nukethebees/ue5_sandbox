#include <lispb/compilation.h>

#include <lispb/artifact_id.h>

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace lispb {

void Compilation::add_text(std::filesystem::path path, std::string content) {
    assert(text_paths_.size() <= std::numeric_limits<std::uint32_t>::max());

    ArtifactId const id{static_cast<std::uint32_t>(text_paths_.size())};
    text_paths_.push_back(std::move(path));
    text_contents_.push_back(std::move(content));
    artifacts.push_back(id);
}

auto Compilation::path(ArtifactId const id) const -> std::filesystem::path const& {
    return text_paths_.at(id.index());
}

auto Compilation::text(ArtifactId const id) const -> std::string const& {
    return text_contents_.at(id.index());
}

}
