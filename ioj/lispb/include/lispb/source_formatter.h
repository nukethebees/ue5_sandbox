#pragma once
#include <lispb/indices.h>

#include <filesystem>
namespace lispb {
class Sources;
auto format_source_file(Diagnostics& diagnostics,
                        Sources& sources,
                        std::filesystem::path const& file) -> DiagnosticId;
}
