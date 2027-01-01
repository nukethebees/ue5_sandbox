#pragma once
#include <ioj/strings.h>

#include <bee/indices.h>

#include <string_view>
namespace bee {
class Sources;
auto format_source_file(Diagnostics& diagnostics,
                        ioj::Strings& strings,
                        Sources& sources,
                        std::string_view file) noexcept -> DiagnosticId;
}
