#pragma once
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/syntax/indices.h>

#include <filesystem>
#include <span>
#include <vector>

namespace lispb {
class Compiler;

struct LoadedTypeRegistry {
    TypeRegistry types;
    std::vector<SourceFileId> sources;
};

auto load_type_registry(Compiler& compiler, std::filesystem::path const& root)
    -> LoadedTypeRegistry;
auto analyze_module_source(Compiler& compiler, lispb::SourceFileId file)
    -> std::vector<ModuleHandle>;

auto load_sources(Compiler& compiler,
                  LoadedTypeRegistry const& registry,
                  std::span<std::filesystem::path const> module_paths) -> Manifest;

auto load_sources(Compiler& compiler,
                  std::filesystem::path const& types_path,
                  std::span<std::filesystem::path const> module_paths) -> Manifest;

} // namespace lispb
