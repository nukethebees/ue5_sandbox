#include <ioj/bridge/level_catalog.h>

#include <ioj/files.h>
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/levels/level_definition.h>
#include <ioj/profiles/progression.h>

namespace ioj::bridge {
auto make_catalog_rows(levels::authoring::DefinitionCatalog const& catalog,
                       std::span<profiles::ScoreRecord const> records,
                       bool unlock_all) -> presentation::LevelCatalog {
    presentation::LevelCatalog rows;
    auto append_error = [&](std::string const& error) {
        if (!rows.error.empty()) {
            rows.error += '\n';
        }
        rows.error += error;
    };
    auto const progress{profiles::summarize_all_level_progress(records)};
    rows.levels.reserve(catalog.levels.size());
    for (auto const& entry : catalog.levels) {
        auto& row{rows.levels.emplace_back()};
        row.path = path_to_utf8(entry.source_path);
        row.script = entry.source_text;
        if (!entry.definition) {
            row.error = levels::format_diagnostics(entry.definition.error());
            append_error(row.error);
            continue;
        }

        auto const& definition{*entry.definition};
        row.metadata = definition.metadata();
        row.category = levels::authoring::catalog_category(definition);
        row.team_count = levels::participating_team_count(definition);
        row.entity_count = definition.entities().size();
        if (auto const found{progress.find(row.metadata->id.value)}; found != progress.end()) {
            row.progress = found->second;
        }
        row.indicator = profiles::level_completion_indicator_state(row.progress,
                                                                   row.metadata->par_time_seconds);
        row.prerequisites = profiles::evaluate_unlock(definition.unlock_level_ids(), progress);
        row.unlocked = row.prerequisites.unlocked(unlock_all);
    }
    for (auto const& entry : catalog.campaigns) {
        if (entry.definition) {
            rows.campaigns.push_back(*entry.definition);
        } else {
            append_error(levels::format_diagnostics(entry.definition.error()));
        }
    }
    return rows;
}
}
