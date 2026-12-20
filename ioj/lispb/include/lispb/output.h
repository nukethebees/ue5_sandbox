#pragma once

#include <lispb/error_or.h>
#include <lispb/output_files.h>

#include <cstddef>
#include <filesystem>
#include <vector>

namespace lispb {
struct PublicationOptions;

struct OutdatedFile {
    std::size_t index;
    std::filesystem::path relative;
};

[[nodiscard]] auto compare_files(Diagnostics& diagnostics,
                                 OutputFiles const& files,
                                 PublicationOptions const& options)
    -> ErrorOr<std::vector<OutdatedFile>>;

auto publish(Diagnostics& diagnostics, OutputFiles const& files, PublicationOptions const& options)
    -> DiagnosticId;

} // namespace lispb
