#pragma once

#include <ioj/file_manager.h>

#include <lispb/error_or.h>
#include <lispb/output_files.h>

#include <cstddef>
#include <vector>

namespace lispb {
struct PublicationOptions;

struct OutdatedFile {
    std::size_t index;
    ioj::FileId relative;
    ioj::FileId destination;
};

struct OutputComparison {
    ioj::FileManager files;
    std::vector<OutdatedFile> outdated;
};

[[nodiscard]] auto compare_files(Diagnostics& diagnostics,
                                 OutputFiles const& files,
                                 PublicationOptions const& options) noexcept
    -> ErrorOr<OutputComparison>;

auto publish(Diagnostics& diagnostics,
             OutputFiles const& files,
             PublicationOptions const& options) noexcept -> DiagnosticId;

} // namespace lispb
