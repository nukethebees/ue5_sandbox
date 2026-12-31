#include <ioj/bridge/level_catalog.h>

#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/level_definition.h>

namespace ioj::bridge {
auto make_catalog_rows(levels::authoring::DefinitionCatalog const& catalog)
    -> presentation::LevelCatalog {
    presentation::LevelCatalog rows;
    rows.levels.reserve(catalog.levels.entries.size());
    for (auto const& entry : catalog.levels.entries) {
        auto& row{rows.levels.emplace_back()};
        auto const& definition{catalog.levels.definitions[entry.index]};
        row.metadata = definition.metadata();
        row.category = levels::authoring::catalog_category(definition);
        row.team_count = levels::participating_team_count(definition);
        row.entity_count = definition.entities().size();
    }
    return rows;
}
}
