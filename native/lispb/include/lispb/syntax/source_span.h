#pragma once

#include <lispb/syntax/indices.h>

#include <cstdint>
namespace lispb {

struct SourceSpan {
    SourceFileId file;
    std::uint32_t offset{};
    std::uint32_t end_offset{};
    ExpansionId expansion;
};

}
