#pragma once
#include <ioj/s7/sources.h>

#include <cstdint>

namespace ioj::levels::authoring {
struct DefinitionEntry {
    s7::S7FileIndex source{s7::S7FileIndex::Invalid};
    std::uint32_t index{};
};
}
