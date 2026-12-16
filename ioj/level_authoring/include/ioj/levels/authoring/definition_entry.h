#pragma once
#include <ioj/s7/sources.h>

#include <cstdint>

namespace ioj::levels::authoring {
enum class DefinitionEntryKind : std::uint8_t { Success, Failure };

struct DefinitionEntry {
    [[nodiscard]] auto succeeded() const -> bool { return kind == DefinitionEntryKind::Success; }

    s7::S7FileIndex source{s7::S7FileIndex::Invalid};
    DefinitionEntryKind kind{DefinitionEntryKind::Failure};
    std::uint32_t index{};
};
}
