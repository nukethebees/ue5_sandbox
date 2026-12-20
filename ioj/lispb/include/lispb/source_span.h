#pragma once

#include <lispb/syntax_indices.h>

#include <cstdint>

namespace lispb {

using SourceByteOffset = std::uint32_t;

// Byte range [offset, end_offset) in the source file.
struct SourceSpan {
    SourceFileId file;
    SourceByteOffset offset{};
    SourceByteOffset end_offset{};
    ExpansionId expansion;
};

}
