#pragma once

#include <filesystem>

namespace lispb {
struct Compilation;
struct PublicationOptions;

[[nodiscard]] auto compare_artifacts(Compilation const& compilation,
                                     PublicationOptions const& options) -> int;
[[nodiscard]] auto publish(Compilation const& compilation, PublicationOptions const& options)
    -> int;
void write_depfile(std::filesystem::path const& path,
                   Compilation const& compilation,
                   PublicationOptions const& options);

} // namespace lispb
