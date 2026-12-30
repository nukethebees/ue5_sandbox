#pragma once
#include <ioj/strings.h>

#include <lispb/indices.h>

#include <string_view>
namespace lispb {
class Sources;
auto format_source_file(Diagnostics& diagnostics,
                        ioj::Strings& strings,
                        Sources& sources,
                        std::string_view file) noexcept -> DiagnosticId;
}
