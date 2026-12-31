#include <ioj/bridge/level_catalog.h>

#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/levels/level_definition.h>

namespace ioj::bridge {
auto make_catalog_rows(levels::authoring::DefinitionCatalog const& catalog)
    -> presentation::LevelCatalog {
    presentation::LevelCatalog rows;
    auto append_error = [&](std::string const& error) {
        if (!rows.error.empty()) {
            rows.error += '\n';
        }
        rows.error += error;
    };

    rows.levels.reserve(catalog.levels.entries.size());
    for (auto const& entry : catalog.levels.entries) {
        auto& row{rows.levels.emplace_back()};
        row.source = entry.source;
        if (!entry.succeeded()) {
            row.error = levels::format_diagnostics(catalog.levels.diagnostics[entry.index]);
            append_error(row.error);
            continue;
        }

        auto const& definition{catalog.levels.definitions[entry.index]};
        row.metadata = definition.metadata();
        row.category = levels::authoring::catalog_category(definition);
        row.team_count = levels::participating_team_count(definition);
        row.entity_count = definition.entities().size();
    }
    for (auto const& entry : catalog.campaigns.entries) {
        if (!entry.succeeded()) {
            append_error(levels::format_diagnostics(catalog.campaigns.diagnostics[entry.index]));
        }
    }
    return rows;
}
}
