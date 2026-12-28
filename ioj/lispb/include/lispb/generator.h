#pragma once
#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/error_or.h>
#include <lispb/output_files.h>

#include <filesystem>
#include <span>
#include <vector>

namespace lispb {
class Constants;
class TypeGraph;
class TypeLayouts;
struct S7Exports;
}

namespace lispb::cpp {
class CppIR;
struct CppExport;

struct ModuleLowerer {
    Diagnostics& diagnostics;
    CppIR& ir;
    TypeGraph const& graph;

    auto lower_modules(CppExport output,
                       TypeLayouts layouts,
                       S7Exports const& exports,
                       Constants const& constants) -> ErrorOr<std::vector<CppFileDefinition>>;
};

struct ModuleRenderer {
    Diagnostics& diagnostics;
    CppIR const& ir;

    auto render_files(std::span<CppFileDefinition const> files) -> ErrorOr<OutputFiles>;
};

struct FileFormatter {
    Diagnostics& diagnostics;
    std::filesystem::path const& project_root;

    auto format_files(OutputFiles& files) -> DiagnosticId;
};
}
