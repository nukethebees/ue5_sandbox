#include <bee/source_location.h>

#include <bee/source_span.h>
#include <bee/sources.h>

#include <format>
#include <string>

namespace bee {

auto format_location(Sources const& sources, SourceSpan const span) -> std::string {
    auto const location{sources.location(span)};
    return std::format("{}:{}:{}", location.path, location.line, location.column);
}

}
