#include <lispb/source_location.h>

#include <ioj/string_encoding.h>

#include <lispb/source_span.h>
#include <lispb/sources.h>

#include <cassert>
#include <format>
#include <string>

namespace lispb {

auto format_location(Sources const& sources, SourceSpan const span) -> std::string {
    ioj::StringDecodeBuffer buffer;
    auto const location{sources.location(span, buffer)};
    return std::format("{}:{}:{}", location.path, location.line, location.column);
}

}
