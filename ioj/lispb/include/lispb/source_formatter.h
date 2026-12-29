#pragma once
#include <ioj/string_id.h>

#include <lispb/indices.h>

#include <filesystem>
namespace lispb {
class Sources;
auto format_source_file(Diagnostics& diagnostics,
                        ioj::Strings& strings,
                        Sources& sources,
                        std::filesystem::path const& file) -> DiagnosticId;
}
