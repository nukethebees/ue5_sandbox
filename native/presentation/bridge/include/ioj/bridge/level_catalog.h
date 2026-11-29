#pragma once

#include <ioj/presentation/level_catalog.h>
#include <ioj/profiles/score_record.h>

#include <span>

namespace ioj::levels::authoring {
struct DefinitionCatalog;
}

namespace ioj::bridge {
auto make_catalog_rows(levels::authoring::DefinitionCatalog const& catalog,
                       std::span<profiles::ScoreRecord const> records,
                       bool unlock_all) -> presentation::LevelCatalog;
}
