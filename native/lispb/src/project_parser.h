#pragma once

#include <lispb/indices.h>
#include <lispb/rooted_path.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>

#include <filesystem>
#include <string_view>
#include <vector>

namespace lispb {
class Project;
class Syntax;

class ProjectParser {
  public:
    explicit ProjectParser(lispb::Syntax& syntax);
    auto parse(lispb::SourceFileId file,
               lispb::HandleRange forms,
               std::filesystem::path const& project_path) -> Project;
  private:
    auto names(lispb::FormId form, std::string_view purpose) -> std::vector<StringId>;
    auto output_path(lispb::FormId form, std::string_view purpose) -> RootedPath;
    lispb::Syntax& syntax_;
};

}
