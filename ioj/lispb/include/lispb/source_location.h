#pragma once

#include <ioj/string_view.h>

#include <cstdint>
#include <string>

namespace lispb {

struct SourceLocation {
    std::uint32_t line{1};
    std::uint32_t column{1};
    ioj::StringView path;
};

class Sources;
struct SourceSpan;
auto format_location(Sources const& sources, SourceSpan span) -> std::string;

}
