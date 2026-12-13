#pragma once

#include <cstdint>
namespace ioj::levels {
class LevelDefinition;
}

namespace ioj::levels::authoring {
enum class LevelCatalogCategory : std::uint8_t { Playable, BattleViewer, Benchmark };

[[nodiscard]] auto catalog_category(LevelDefinition const& definition) noexcept
    -> LevelCatalogCategory;
}
