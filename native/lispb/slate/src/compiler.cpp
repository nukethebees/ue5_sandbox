#include <slate_codegen/compiler.h>

#include "parser.h"
#include "renderer.h"

#include <codegen/ast/cpp_files.h>
#include <codegen/ast/cpp_ir.h>
#include <codegen/ast/cpp_renderer.h>
#include <codegen/format_expansion.h>
#include <codegen/sexpr/source_expansion.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/compilation.h>
#include <lispb/strings.h>
#include <slate_codegen/document.h>
#include <slate_codegen/indices.h>
#include <slate_codegen/source_options.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace slate_codegen {

void compile_sources(lispb::codegen::sexpr::Syntax& syntax,
                     detail::Document& document,
                     lispb::codegen::CppIR& ir,
                     lispb::Compilation& result,
                     SourceOptions const& options,
                     bool const emit) {
    auto const source_root{std::filesystem::absolute(options.source_root).lexically_normal()};
    std::vector<std::filesystem::path> include_directories;
    include_directories.reserve(options.include_directories.size());
    for (auto const& directory : options.include_directories) {
        include_directories.push_back(
            (directory.is_absolute() ? directory : source_root / directory).lexically_normal());
    }

    for (auto const& input : options.inputs) {
        auto const preprocessed{lispb::codegen::sexpr::expand_source(
            syntax,
            syntax.sources().load(source_root / input, input.filename().generic_string()),
            source_root / input,
            include_directories)};
        result.dependencies.insert(result.dependencies.end(),
                                   preprocessed.dependencies.begin(),
                                   preprocessed.dependencies.end());
        compile_declarations(
            syntax, document, ir, result, input.generic_string(), preprocessed.forms, emit);
    }
}

void compile_declarations(lispb::codegen::sexpr::Syntax& syntax,
                          detail::Document& document,
                          lispb::codegen::CppIR& ir,
                          lispb::Compilation& result,
                          std::string_view path,
                          lispb::codegen::sexpr::HandleRange forms,
                          bool emit) {
    auto const first{document.declarations.size()};
    detail::parse(syntax, forms, document);
    if (!emit) {
        return;
    }
    auto const end{document.declarations.size()};
    for (auto index{first}; index < end; ++index) {
        auto const file{detail::lower(path,
                                      syntax.sources(),
                                      document,
                                      detail::DeclarationId{static_cast<std::uint32_t>(index)},
                                      ir)};
        auto const file_index{ir.files.index(file)};
        ir.merge_adjacent_namespaces(file);
        result.add_text(std::filesystem::path{ir.strings.view(ir.files.path[file_index])},
                        lispb::codegen::CppRenderer{ir}.render(file),
                        ir.files.flags[file_index].format_generated());
    }
}

auto expand_sources(lispb::codegen::sexpr::Syntax& syntax, SourceOptions const& options)
    -> std::string {
    auto const source_root{std::filesystem::absolute(options.source_root).lexically_normal()};
    std::vector<std::filesystem::path> include_directories;
    include_directories.reserve(options.include_directories.size());
    for (auto const& directory : options.include_directories) {
        include_directories.push_back(
            (directory.is_absolute() ? directory : source_root / directory).lexically_normal());
    }

    std::string result;
    for (auto const& input : options.inputs) {
        auto const preprocessed{lispb::codegen::sexpr::expand_source(
            syntax,
            syntax.sources().load(source_root / input, input.filename().generic_string()),
            source_root / input,
            include_directories)};
        if (!result.empty()) {
            result += '\n';
        }
        result += lispb::codegen::format_expansion(syntax, preprocessed.forms);
    }
    return result;
}

}
