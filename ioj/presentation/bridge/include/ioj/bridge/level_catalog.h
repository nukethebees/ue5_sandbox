#pragma once

#include <ioj/presentation/level_catalog.h>

namespace ioj::levels::authoring {
struct DefinitionCatalog;
}

namespace ioj::bridge {
auto make_catalog_rows(levels::authoring::DefinitionCatalog const& catalog)
    -> presentation::LevelCatalog;
}
