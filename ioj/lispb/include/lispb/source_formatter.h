#pragma once
#include <lispb/indices.h>

#include <filesystem>
namespace lispb {
class Sources;
auto format_source_file(Diagnostics& diagnostics,
                        Strings& strings,
                        Sources& sources,
                        std::filesystem::path const& file) -> DiagnosticId;
}
