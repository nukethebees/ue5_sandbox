#pragma once

#include <lispb/syntax_indices.h>

#include <cstdint>

namespace lispb {

using SourceOffset = std::uint32_t;

// Byte range [offset, end_offset) in the source file.
struct SourceSpan {
    SourceFileId file;
    SourceOffset offset{};
    SourceOffset end_offset{};
    ExpansionId expansion;
};

}
