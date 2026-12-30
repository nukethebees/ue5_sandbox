#pragma once
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/s7/ast_result.h>
#include <ioj/s7/sources.h>

#include <optional>
#include <string_view>

namespace ioj::s7 {
struct ModuleInput;
}

namespace ioj::levels::authoring {
using CatalogReadResult = std::expected<DefinitionCatalog, Diagnostics>;

// Each read evaluates the selected file and its imports in a fresh interpreter.
// Catalog entries are relative to the catalog directory, also the default library.
[[nodiscard]] auto read_root_file(s7::S7Sources& sources,
                                  std::string_view path,
                                  std::optional<std::string_view> script_root = std::nullopt)
    -> CatalogReadResult;

// Without an explicit library, use the parent of the level's containing directory.
[[nodiscard]] auto read_script_file(s7::S7Sources& sources,
                                    std::string_view path,
                                    std::optional<std::string_view> script_root,
                                    char const* export_name,
                                    s7::ModuleInput* module = nullptr,
                                    s7::S7FileIndex* source = nullptr)
    -> std::expected<s7::Ast, Diagnostics>;
}
