#include <slate_codegen/compiler.h>

#include "parser.h"
#include "renderer.h"

#include <codegen/ast/cpp_files.h>
#include <codegen/ast/cpp_ir.h>
#include <codegen/format_expansion.h>
#include <codegen/generator.h>
#include <codegen/sexpr/reader.h>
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

    for (auto const& input : options.inputs) {
        auto file{syntax.sources().load(source_root / input, input.generic_string())};
        auto forms{lispb::codegen::sexpr::expand_source(syntax, file)};
        result.dependencies.push_back(source_root / input);
        compile_declarations(syntax, document, ir, result, input.generic_string(), forms, emit);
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
    std::vector<lispb::codegen::CppFileId> files;
    for (auto index{first}; index < end; ++index) {
        auto const file{detail::lower(path,
                                      syntax.sources(),
                                      document,
                                      detail::DeclarationId{static_cast<std::uint32_t>(index)},
                                      ir)};
        files.push_back(file);
    }
    for (auto& artifact : lispb::codegen::render_files(ir, files)) {
        result.add_text(
            std::move(artifact.path), std::move(artifact.content), artifact.format_generated);
    }
}

auto expand_sources(lispb::codegen::sexpr::Syntax& syntax, SourceOptions const& options)
    -> std::string {
    auto const source_root{std::filesystem::absolute(options.source_root).lexically_normal()};

    std::string result;
    for (auto const& input : options.inputs) {
        auto file{syntax.sources().load(source_root / input, input.generic_string())};
        auto forms{lispb::codegen::sexpr::expand_source(syntax, file)};
        if (!result.empty()) {
            result += '\n';
        }
        result += lispb::codegen::format_expansion(syntax, forms);
    }
    return result;
}

}
