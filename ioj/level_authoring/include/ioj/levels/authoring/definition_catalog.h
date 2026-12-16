#pragma once
#include <ioj/levels/authoring/definition_entry.h>
#include <ioj/levels/campaign_definition.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/levels/level_definition.h>

#include <expected>
#include <utility>
#include <vector>

namespace ioj::levels::authoring {
template <typename Definition>
struct DefinitionStorage {
    void append(s7::S7FileIndex source, std::expected<Definition, Diagnostics> result) {
        if (result) {
            entries.push_back({source,
                               DefinitionEntryKind::Success,
                               static_cast<std::uint32_t>(definitions.size())});
            definitions.push_back(std::move(*result));
        } else {
            entries.push_back({source,
                               DefinitionEntryKind::Failure,
                               static_cast<std::uint32_t>(diagnostics.size())});
            diagnostics.push_back(std::move(result.error()));
        }
    }

    std::vector<DefinitionEntry> entries;
    std::vector<Definition> definitions;
    std::vector<Diagnostics> diagnostics;
};

struct DefinitionCatalog {
    DefinitionCatalog(s7::S7Sources const& sources,
                      DefinitionStorage<LevelDefinition> level_entries,
                      DefinitionStorage<CampaignDefinition> campaign_entries);

    DefinitionStorage<LevelDefinition> levels;
    DefinitionStorage<CampaignDefinition> campaigns;
};
}
