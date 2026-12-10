#pragma once
#include <codegen/sexpr/reader.h>

#include <filesystem>
#include <vector>
namespace lispb::codegen::sexpr {
enum class IncludeContents { macros, declarations };

struct ExpandedSource {
    lispb::codegen::sexpr::HandleRange forms;
    std::vector<std::filesystem::path> dependencies;
};

auto expand_source(Syntax& syntax,
                   SourceFileId file,
                   std::filesystem::path const& input,
                   std::vector<std::filesystem::path> const& include_directories = {},
                   IncludeContents contents = IncludeContents::macros) -> ExpandedSource;

}
