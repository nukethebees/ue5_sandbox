#pragma once

#include <codegen/sexpr/handle_range.h>
#include <codegen/sexpr/parser.h>
#include <lispb/rooted_path.h>

#include <filesystem>
#include <string_view>
#include <vector>

namespace lispb {
class Project;

class ProjectParser {
  public:
    explicit ProjectParser(codegen::sexpr::Syntax& syntax);
    auto parse(codegen::sexpr::SourceFileId file,
               codegen::sexpr::HandleRange forms,
               std::filesystem::path const& project_path) -> Project;
  private:
    auto names(codegen::sexpr::FormId form, std::string_view purpose) -> std::vector<StringId>;
    auto output_path(codegen::sexpr::FormId form, std::string_view purpose) -> RootedPath;
    codegen::sexpr::Syntax& syntax_;
    codegen::sexpr::Parser parser_;
};

}
