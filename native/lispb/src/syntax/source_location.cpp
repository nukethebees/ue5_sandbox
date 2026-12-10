#include <lispb/syntax/source_location.h>

#include <lispb/syntax/source_error.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

#include <cassert>
#include <format>
#include <string>

namespace lispb {

auto format_location(Sources const& sources, SourceSpan const span) -> std::string {
    auto const location{sources.location(span)};
    return std::format("{}:{}:{}", location.path, location.line, location.column);
}

}
