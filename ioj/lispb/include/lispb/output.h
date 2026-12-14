#pragma once

namespace lispb {
struct Compilation;
struct PublicationOptions;

[[nodiscard]] auto compare_artifacts(Compilation const& compilation,
                                     PublicationOptions const& options) -> int;
[[nodiscard]] auto publish(Compilation const& compilation, PublicationOptions const& options)
    -> int;

} // namespace lispb
