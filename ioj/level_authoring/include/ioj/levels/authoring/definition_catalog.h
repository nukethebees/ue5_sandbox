#pragma once
#include <ioj/levels/authoring/definition_entry.h>
#include <ioj/levels/campaign_definition.h>
#include <ioj/levels/level_definition.h>
#include <ioj/s7/ast.h>
#include <ioj/s7/sources.h>
#include <ioj/virtual_array.h>

#include <optional>
#include <string_view>
#include <utility>

namespace ioj::s7 {
struct ModuleInput;
}

namespace ioj::levels::authoring {
template <typename Definition>
struct DefinitionStorage {
    void append(s7::S7FileIndex source, Definition definition) {
        entries.push_back({source, definitions.size()});
        definitions.push_back(std::move(definition));
    }

    VirtualArray<DefinitionEntry> entries;
    VirtualArray<Definition> definitions;
};

struct DefinitionCatalog {
    DefinitionCatalog(DefinitionStorage<LevelDefinition> level_entries,
                      DefinitionStorage<CampaignDefinition> campaign_entries);

    DefinitionStorage<LevelDefinition> levels;
    DefinitionStorage<CampaignDefinition> campaigns;
};

// Each read evaluates the selected file and its imports in a fresh interpreter.
// Catalog entries are relative to the catalog directory, also the default library.
[[nodiscard]] auto read_root_file(s7::S7Sources& sources,
                                  std::string_view path,
                                  std::optional<std::string_view> script_root = std::nullopt)
    -> DefinitionCatalog;

// Without an explicit library, use the parent of the level's containing directory.
[[nodiscard]] auto read_script_file(s7::S7Sources& sources,
                                    std::string_view path,
                                    std::optional<std::string_view> script_root,
                                    char const* export_name,
                                    s7::ModuleInput* module = nullptr,
                                    s7::S7FileIndex* source = nullptr) -> s7::Ast;
}
