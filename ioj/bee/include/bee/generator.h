#pragma once
#include <ioj/virtual_array.h>

#include <bee/cpp/cpp_file_definition.h>
#include <bee/error_or.h>
#include <bee/output_files.h>

#include <span>
#include <string_view>

namespace bee {
class Constants;
class TypeGraph;
class TypeLayouts;
struct S7Exports;
}

namespace bee::cpp {
class CppIR;
struct CppExport;

struct ModuleLowerer {
    Diagnostics& diagnostics;
    CppIR& ir;
    TypeGraph const& graph;

    auto lower_modules(CppExport output,
                       TypeLayouts layouts,
                       S7Exports const& exports,
                       Constants const& constants) -> ErrorOr<ioj::VirtualArray<CppFileDefinition>>;
};

struct ModuleRenderer {
    Diagnostics& diagnostics;
    CppIR const& ir;

    auto render_files(std::span<CppFileDefinition const> files) -> ErrorOr<OutputFiles>;
};

struct FileFormatter {
    Diagnostics& diagnostics;

    auto format_files(OutputFiles& files, std::string_view project_root) -> DiagnosticId;
};
}
