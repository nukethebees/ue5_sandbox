#pragma once

#include <ioj/file_manager.h>
#include <ioj/virtual_array.h>

#include <bee/error_or.h>
#include <bee/output_files.h>

#include <cstdint>

namespace bee {
struct PublicationOptions;

struct OutdatedFile {
    std::uint32_t index;
    ioj::FileId relative;
    ioj::FileId destination;
};

struct OutputComparison {
    ioj::FileManager files;
    ioj::VirtualArray<OutdatedFile> outdated;
};

[[nodiscard]] auto compare_files(Diagnostics& diagnostics,
                                 OutputFiles const& files,
                                 PublicationOptions const& options) noexcept
    -> ErrorOr<OutputComparison>;

auto publish(Diagnostics& diagnostics,
             OutputFiles const& files,
             PublicationOptions const& options) noexcept -> DiagnosticId;

} // namespace bee
