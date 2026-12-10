#pragma once
#include <lispb/loaded_type_registry.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/syntax/indices.h>

#include <filesystem>
#include <span>
#include <vector>

namespace lispb {
struct CompilerStorage;
}

namespace lispb::codegen {

auto load_type_registry(CompilerStorage& storage, std::filesystem::path const& root)
    -> LoadedTypeRegistry;
auto parse_module_source(CompilerStorage& storage, lispb::SourceFileId file)
    -> std::vector<ModuleHandle>;

auto load_sources(CompilerStorage& storage,
                  LoadedTypeRegistry const& registry,
                  std::span<std::filesystem::path const> module_paths) -> Manifest;

auto load_sources(CompilerStorage& storage,
                  std::filesystem::path const& types_path,
                  std::span<std::filesystem::path const> module_paths) -> Manifest;

} // namespace lispb::codegen
