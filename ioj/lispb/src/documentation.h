#pragma once

#include <lispb/indices.h>

#include <filesystem>
#include <span>
#include <string_view>

namespace lispb {
struct Compilation;
class TypeGraph;

struct S7Exports;

auto generate_documentation(Diagnostics& diagnostics,
                            Compilation& compilation,
                            TypeGraph const& graph,
                            S7Exports const& exports,
                            std::filesystem::path const& path,
                            std::span<std::string_view const> roots) -> DiagnosticId;
}
