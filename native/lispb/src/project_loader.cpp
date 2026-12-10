#include <lispb/project_loader.h>

#include "project_parser.h"

#include <lispb/project.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

#include <utility>

namespace lispb {
auto load_project(lispb::Syntax& syntax, std::filesystem::path const& path) -> Project {
    auto const project_path{std::filesystem::absolute(path).lexically_normal()};
    auto const file{syntax.sources().load(project_path)};
    return parse_project(syntax, file, project_path);
}
auto parse_project(lispb::Syntax& syntax,
                   lispb::SourceFileId file,
                   std::filesystem::path const& path) -> Project {
    auto forms{lispb::expand_source(syntax, file)};
    auto project{ProjectParser{syntax}.parse(
        file, forms, std::filesystem::absolute(path).lexically_normal())};
    project.dependencies.push_back(path);
    return project;
}
}
